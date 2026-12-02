#!/usr/bin/env python3
"""SCWT disc station — laptop-side classify bridge.

The disc ESP32 (firmware/disc-v1, docs/disc-v1.md §3) runs the sort cycle
and, at its CAPTURE state, publishes an MQTT event:

    topic:   ecoloop/stations/{STATION_CODE}/event
    payload: {"event": "classify_request", "station_id": "ST-001",
              "operation_id": "OP-…", "mechanism": "disc"}

and waits <= 5 s for the laptop's answer on the command topic:

    topic:   ecoloop/stations/{STATION_CODE}/command
    payload: {"command": "classify_result", "operation_id": "OP-…",
              "class": "plastic", "conf": 0.87}

This bridge is that laptop-side responder: it obtains a frame from the
station camera (or a test image file), sends it to the existing EcoLoop
ai-service `POST /predict`, and publishes the `classify_result`.

Honesty rules (same as the rest of the project):
  * The model class is passed through unchanged (plastic/metal/paper/
    other) — the firmware maps classes to disc sectors.
  * If the ai-service quality gate rejects the frame (HTTP 422:
    NO_OBJECT / LOW_QUALITY / CORRUPT_IMAGE), the bridge publishes
    {"class": null} — the firmware's documented empty-capture outcome
    (NO_OBJ / LOW_CONF -> REJECT_HOLD).
  * If no frame can be obtained (no camera, missing file) or the
    ai-service is unreachable, the bridge publishes {"gate": "hold"} —
    the firmware's documented hold outcome. It NEVER fabricates a class
    or a confidence.

Configuration is via environment (see README.md). Defaults match the
repo dev stack (scripts/dev_up.sh): broker 127.0.0.1:1884, user
`backend` (password from MQTT_PASSWORD / BRIDGE_MQTT_PASSWORD — dev_up
generates a per-run random one), ai-service http://127.0.0.1:8051.
"""
from __future__ import annotations

import json
import logging
import os
import sys
import time
from pathlib import Path

import httpx
import paho.mqtt.client as mqtt

log = logging.getLogger("station-bridge")

# --------------------------------------------------------------------------
# Configuration (environment)
# --------------------------------------------------------------------------
BROKER_HOST = os.environ.get("BRIDGE_MQTT_HOST", "127.0.0.1")
BROKER_PORT = int(os.environ.get("BRIDGE_MQTT_PORT", "1884"))
BROKER_USER = os.environ.get("BRIDGE_MQTT_USER", "backend")
BROKER_PASS = os.environ.get(
    "BRIDGE_MQTT_PASSWORD", os.environ.get("MQTT_PASSWORD", "")
)
TOPIC_PREFIX = os.environ.get("BRIDGE_TOPIC_PREFIX", "ecoloop/stations")
AI_URL = os.environ.get("BRIDGE_AI_URL", "http://127.0.0.1:8051").rstrip("/")
AI_TIMEOUT_S = float(os.environ.get("BRIDGE_AI_TIMEOUT_S", "4.0"))

# Frame source: "file" (BRIDGE_IMAGE_PATH) or "camera" (BRIDGE_CAMERA_INDEX)
FRAME_SOURCE = os.environ.get("BRIDGE_FRAME_SOURCE", "file").lower()
IMAGE_PATH = os.environ.get("BRIDGE_IMAGE_PATH", "")
CAMERA_INDEX = int(os.environ.get("BRIDGE_CAMERA_INDEX", "0"))


# --------------------------------------------------------------------------
# Frame sources — one interface: get_frame() -> (jpeg_bytes, description)
# raising FrameUnavailable when no honest frame exists.
# --------------------------------------------------------------------------
class FrameUnavailable(Exception):
    pass


class FileFrameSource:
    """Reads an image file fresh on every request (test / replay source)."""

    def get_frame(self) -> tuple[bytes, str]:
        if not IMAGE_PATH:
            raise FrameUnavailable("BRIDGE_IMAGE_PATH is not set")
        path = Path(IMAGE_PATH)
        if not path.is_file():
            raise FrameUnavailable(f"image file not found: {path}")
        return path.read_bytes(), f"file:{path.name}"


class CameraFrameSource:
    """USB/built-in camera via OpenCV. Imported lazily so the bridge runs
    (and fails honestly per-request) on machines without OpenCV."""

    def __init__(self) -> None:
        self._cap = None

    def _open(self):
        try:
            import cv2
        except ImportError as exc:
            raise FrameUnavailable(
                "opencv (cv2) is not installed on this laptop — "
                "pip install opencv-python-headless, or use "
                "BRIDGE_FRAME_SOURCE=file"
            ) from exc
        cap = cv2.VideoCapture(CAMERA_INDEX)
        if not cap.isOpened():
            raise FrameUnavailable(
                f"camera index {CAMERA_INDEX} could not be opened"
            )
        self._cap = cap
        return cap

    def get_frame(self) -> tuple[bytes, str]:
        cap = self._cap or self._open()  # _open raises FrameUnavailable
        import cv2  # safe: _open already imported it successfully
        frame = None
        # Discard a few frames so exposure/focus settle on a fresh frame.
        for _ in range(5):
            ok, candidate = cap.read()
            if ok:
                frame = candidate
        if frame is None:
            self._cap = None
            raise FrameUnavailable(
                f"camera index {CAMERA_INDEX} returned no frame"
            )
        ok, buf = cv2.imencode(".jpg", frame)
        if not ok:
            raise FrameUnavailable("camera frame could not be JPEG-encoded")
        return buf.tobytes(), f"camera:{CAMERA_INDEX}"


def make_frame_source():
    if FRAME_SOURCE == "camera":
        return CameraFrameSource()
    if FRAME_SOURCE == "file":
        return FileFrameSource()
    raise SystemExit(
        f"unknown BRIDGE_FRAME_SOURCE={FRAME_SOURCE!r} (use 'file' or 'camera')"
    )


# --------------------------------------------------------------------------
# Bridge
# --------------------------------------------------------------------------
class ClassifyBridge:
    def __init__(self) -> None:
        self.frames = make_frame_source()
        # trust_env=False: the bridge only talks to a local ai-service, and
        # some hosts ship a no_proxy the httpx parser rejects (e.g. "[::1]"
        # entries) — the same failure the hardware simulator hit.
        self.http = httpx.Client(timeout=AI_TIMEOUT_S, trust_env=False)
        self.mqtt = mqtt.Client(
            mqtt.CallbackAPIVersion.VERSION2, client_id="station-bridge"
        )
        if BROKER_USER:
            self.mqtt.username_pw_set(BROKER_USER, BROKER_PASS or None)
        self.mqtt.on_connect = self._on_connect
        self.mqtt.on_message = self._on_message

    # -- MQTT -------------------------------------------------------------
    def _on_connect(self, client, userdata, flags, reason_code, properties):
        if reason_code != 0:
            log.error("broker connection refused: %s", reason_code)
            return
        topic = f"{TOPIC_PREFIX}/+/event"
        client.subscribe(topic, qos=1)
        log.info("connected to %s:%s, subscribed to %s",
                 BROKER_HOST, BROKER_PORT, topic)

    def _on_message(self, client, userdata, msg):
        try:
            payload = json.loads(msg.payload.decode("utf-8"))
        except (ValueError, UnicodeDecodeError):
            return
        if payload.get("event") != "classify_request":
            return
        parts = msg.topic.split("/")
        if len(parts) != 4:
            return
        station_code = parts[2]
        operation_id = payload.get("operation_id", "")
        try:
            self.handle_classify_request(station_code, operation_id)
        except Exception as exc:  # never leave the station hanging silently
            log.exception("unexpected bridge error for op=%s", operation_id)
            self.mqtt.publish(
                f"{TOPIC_PREFIX}/{station_code}/command",
                json.dumps({
                    "command": "classify_result",
                    "operation_id": operation_id,
                    "gate": "hold",
                    "detail": f"bridge error: {exc}",
                }),
                qos=1,
            )

    # -- classify flow ------------------------------------------------------
    def handle_classify_request(self, station_code: str, operation_id: str):
        t0 = time.perf_counter()
        command_topic = f"{TOPIC_PREFIX}/{station_code}/command"

        def reply(body: dict, why: str):
            body.setdefault("command", "classify_result")
            body.setdefault("operation_id", operation_id)
            self.mqtt.publish(command_topic, json.dumps(body), qos=1)
            elapsed_ms = (time.perf_counter() - t0) * 1000
            log.info(
                "op=%s -> %s (%s) in %.0f ms",
                operation_id, json.dumps(body), why, elapsed_ms,
            )

        try:
            frame, source_desc = self.frames.get_frame()
        except FrameUnavailable as exc:
            reply({"gate": "hold", "detail": f"no frame: {exc}"},
                  "frame unavailable -> hold")
            return

        try:
            resp = self.http.post(
                f"{AI_URL}/predict",
                files={"image": ("frame.jpg", frame, "image/jpeg")},
            )
        except httpx.HTTPError as exc:
            reply({"gate": "hold", "detail": f"ai-service unreachable: {exc}"},
                  "ai-service error -> hold")
            return

        if resp.status_code == 200:
            data = resp.json()
            reply(
                {
                    "class": data["predicted_class"],
                    "conf": round(float(data["confidence"]), 4),
                },
                f"classified via {source_desc}, model={data.get('model')}",
            )
        elif resp.status_code == 422:
            # ai-service quality gate rejected the frame (NO_OBJECT /
            # LOW_QUALITY / CORRUPT_IMAGE): the honest empty-capture
            # outcome the firmware documents.
            code = resp.json().get("code", "REJECTED")
            reply({"class": None, "detail": f"ai gate: {code}"},
                  f"ai gate {code} -> empty capture")
        else:
            reply(
                {"gate": "hold",
                 "detail": f"ai-service HTTP {resp.status_code}"},
                f"ai-service HTTP {resp.status_code} -> hold",
            )

    # -- lifecycle ----------------------------------------------------------
    def run(self):
        log.info(
            "station-bridge starting: broker=%s:%s user=%s ai=%s "
            "frame_source=%s",
            BROKER_HOST, BROKER_PORT, BROKER_USER, AI_URL, FRAME_SOURCE,
        )
        self.mqtt.connect(BROKER_HOST, BROKER_PORT, keepalive=30)
        self.mqtt.loop_forever()


def main() -> int:
    logging.basicConfig(
        level=logging.INFO,
        format="%(asctime)s %(levelname)s %(name)s: %(message)s",
    )
    try:
        ClassifyBridge().run()
    except KeyboardInterrupt:
        return 0
    except Exception as exc:  # broker unreachable at startup, bad config…
        log.error("fatal: %s", exc)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
