#!/usr/bin/env python3
"""End-to-end process simulator for the SCWT rotary DISC station (disc-v1).

WHAT THIS IS
------------
A software stand-in for the physical disc station (ESP32 + disc-v1
firmware, docs/disc-v1.md). It speaks the station's real contracts so a
complete deposit operation can be exercised — and SEEN in the mobile
app — before any hardware exists:

  * MQTT station contract (docs/disc-v1.md §3, docs/mqtt-contract.md):
    heartbeat, `state_changed` events in the disc sequence, a
    `classify_request` at the CAPTURE step, and the terminal
    `deposit_result` LOG event.
  * The laptop classify bridge (station-bridge/) answers the
    `classify_request` with a REAL ai-service classification of the
    frame the bridge is configured to serve — the classes/confidences
    in this run are model outputs, never invented labels.
  * The backend's station-camera contract: like the shipped rotary
    simulator's camera, the station uploads the same frame to
    `POST /api/v1/deposit/capture` (X-Station-Key) so the backend can
    attach ITS authoritative classification, routing and points to the
    session. Only the backend credits points, off the physical
    `deposit_result` event — exactly like the real station.

SIMULATION INPUTS (the physical world this script stands in for)
----------------------------------------------------------------
  * Item weights are simulation inputs, stated per material below
    (plastic bottle 32.0 g, aluminium can 14.5 g, paper 22.0 g) — the
    backend requires a plausible stable weight in the terminal event,
    and a simulator's job is to supply the physical reading.
  * Bin fill percentages are simulated sensor readings (seeded per bin
    below, +1.5% on the target bin per deposit).
Everything else — session, classification, routing, validation, points,
history — flows through the real pipeline (backend + ai-service + MQTT
broker) and is verified against the backend's own API responses.

PREREQUISITES (see SIMULATOR.md)
--------------------------------
  * Dev stack up (scripts/dev_up.sh): broker :1884, ai-service :8051,
    backend :8080.
  * station-bridge running with BRIDGE_FRAME_SOURCE=file and
    BRIDGE_IMAGE_PATH=<the path given as --bridge-frame-path here>;
    this script copies each deposit's frame there before CAPTURE.
  * The backend routing policy must describe the DISC bin layout
    (metal→1, other→2, plastic→3, paper→4 — docs/disc-v1.md §1). The
    seed defaults describe the rotary chute; SIMULATOR.md documents the
    one-time operator update for a disc deployment. This script checks
    the backend's routed position against the disc bin on every deposit
    and fails loudly on a mismatch.

Usage:
    MQTT_PASSWORD=... python3 scripts/simulate_disc_operation.py \
        --register --email sim.user@ecoloop.app --password '...' \
        --frame-dir ~/sim-images --bridge-frame-path ~/sim-images/current.png
"""
from __future__ import annotations

import argparse
import json
import logging
import os
import shutil
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

import httpx
import paho.mqtt.client as mqtt

log = logging.getLogger("sim-disc")

# ---------------------------------------------------------------------------
# Disc station constants (docs/disc-v1.md §1/§4 — mirror of firmware config)
# ---------------------------------------------------------------------------
# Model class -> disc sector. Bins are numbered sector+1 (1..4):
#   0 Metal -> bin 1, 1 Wood ("other") -> bin 2, 2 Plastic -> bin 3,
#   3 Paper -> bin 4.
CLASS_TO_SECTOR = {"metal": 0, "other": 1, "plastic": 2, "paper": 3}
HOME_THETA_DEG = 90.0
DROP_THETA_DEG = 0.0

# The three deposits of one run: (material, frame filename, weight in grams).
# Weights are SIMULATION INPUTS (see header): a plastic bottle, an aluminium
# can, a sheet/cardboard piece.
DEPOSITS = [
    ("plastic", "high_conf_plastic.png", 32.0),
    ("metal", "metal.jpg", 14.5),
    ("paper", "paper.jpg", 22.0),
]

# Simulated bin fill levels (%) in sector order [metal, wood, plastic,
# paper]; the target bin rises 1.5% per deposit. Simulation input.
INITIAL_FILL_PCT = [12.0, 8.0, 20.0, 5.0]


def theta_dep(sector: int) -> float:
    """Deposit pose for sector k: theta_dep(k) = (45 - 90k) mod 360."""
    return float((45 - 90 * sector) % 360)


# ---------------------------------------------------------------------------
# HTTP helpers (backend API)
# ---------------------------------------------------------------------------
class Api:
    def __init__(self, base_url: str) -> None:
        # trust_env=False: all traffic is to the local stack; ambient proxy
        # env vars must not reroute it (same fix as the bridge/simulator).
        self.http = httpx.Client(base_url=base_url, timeout=15.0, trust_env=False)
        self.token: str | None = None

    def _auth(self) -> dict:
        return {"Authorization": f"Bearer {self.token}"} if self.token else {}

    def register(self, name: str, email: str, password: str, faculty_id: str) -> None:
        resp = self.http.post(
            "/auth/register",
            json={
                "name": name,
                "email": email,
                "facultyId": faculty_id,
                "password": password,
            },
        )
        if resp.status_code == 201:
            log.info("[API] registered user %s", email)
        elif resp.status_code == 409:
            log.info("[API] user %s already exists — logging in instead", email)
        else:
            raise SystemExit(f"registration failed: {resp.status_code} {resp.text}")

    def login(self, email: str, password: str) -> dict:
        resp = self.http.post("/auth/login", json={"email": email, "password": password})
        if resp.status_code != 200:
            raise SystemExit(f"login failed: {resp.status_code} {resp.text}")
        data = resp.json()
        self.token = data["token"]
        log.info("[API] logged in as %s (user id %s)", email, data["user"]["id"])
        return data["user"]

    def me(self) -> dict:
        resp = self.http.get("/users/me", headers=self._auth())
        resp.raise_for_status()
        return resp.json()["user"]

    def create_session(self, station_id: str) -> dict:
        resp = self.http.post(
            "/deposit/session",
            json={"station_id": station_id},
            headers=self._auth(),
        )
        if resp.status_code != 200:
            raise SystemExit(f"session creation failed: {resp.status_code} {resp.text}")
        return resp.json()

    def get_deposit(self, operation_id: str) -> dict:
        resp = self.http.get(f"/deposit/{operation_id}", headers=self._auth())
        resp.raise_for_status()
        return resp.json()

    def history(self) -> dict:
        resp = self.http.get("/waste/history", headers=self._auth())
        resp.raise_for_status()
        return resp.json()

    def upload_capture(
        self, operation_id: str, station_code: str, station_key: str, frame: Path
    ) -> dict:
        """The backend's station-camera contract (same as hardware-simulator/
        camera.py): the backend classifies the frame itself and routes."""
        resp = self.http.post(
            "/deposit/capture",
            files={"image": (frame.name, frame.read_bytes(), "image/png")},
            data={"operation_id": operation_id, "station_code": station_code},
            headers={"X-Station-Key": station_key},
        )
        if resp.status_code != 200:
            raise SystemExit(
                f"backend capture failed: {resp.status_code} {resp.text}"
            )
        return resp.json()


# ---------------------------------------------------------------------------
# The simulated disc station
# ---------------------------------------------------------------------------
class DiscStation:
    def __init__(self, args: argparse.Namespace) -> None:
        self.code = args.station_code
        self.prefix = args.topic_prefix
        self.step_delay = args.step_delay
        self.fill_pct = list(INITIAL_FILL_PCT)
        self._capture_request: dict | None = None
        self._classify_result: dict | None = None
        self._route: dict | None = None

        self.mqtt = mqtt.Client(
            mqtt.CallbackAPIVersion.VERSION2,
            client_id=f"sim-disc-{self.code.lower()}",
            clean_session=True,
        )
        if args.mqtt_user:
            self.mqtt.username_pw_set(args.mqtt_user, args.mqtt_password or None)
        # LWT mirrors the firmware: the broker marks the station offline.
        lwt = json.dumps(
            {"station_id": self.code, "status": "offline", "mechanism": "disc"}
        )
        self.mqtt.will_set(self.topic("heartbeat"), lwt, qos=1, retain=True)
        self.mqtt.on_connect = self._on_connect
        self.mqtt.on_message = self._on_message

    def topic(self, suffix: str) -> str:
        return f"{self.prefix}/{self.code}/{suffix}"

    # -- MQTT plumbing ------------------------------------------------------
    def _on_connect(self, client, userdata, flags, reason_code, properties):
        if reason_code != 0:
            raise SystemExit(f"broker connection refused: {reason_code}")
        client.subscribe(self.topic("command"), qos=1)
        log.info("[MQTT] connected, subscribed to %s", self.topic("command"))

    def _on_message(self, client, userdata, msg):
        try:
            payload = json.loads(msg.payload.decode("utf-8"))
        except (ValueError, UnicodeDecodeError):
            return
        kind = payload.get("command")
        if kind == "capture_request":
            self._capture_request = payload
            log.info("[MQTT] << capture_request op=%s", payload.get("operation_id"))
        elif kind == "classify_result":
            self._classify_result = payload
            log.info("[MQTT] << classify_result op=%s body=%s",
                     payload.get("operation_id"), json.dumps(payload))
        elif kind == "route":
            self._route = payload
            log.info("[MQTT] << route op=%s destination=%s mode=%s",
                     payload.get("operation_id"),
                     payload.get("destination_position"), payload.get("mode"))

    def _publish(self, suffix: str, payload: dict, retain: bool = False) -> None:
        self.mqtt.publish(self.topic(suffix), json.dumps(payload), qos=1,
                          retain=retain)

    def connect(self, host: str, port: int) -> None:
        self.mqtt.connect(host, port, keepalive=30)
        self.mqtt.loop_start()
        self.heartbeat("IDLE", HOME_THETA_DEG)

    def stop(self) -> None:
        self.heartbeat("IDLE", HOME_THETA_DEG)
        self.mqtt.disconnect()
        self.mqtt.loop_stop()

    # -- station emissions ----------------------------------------------------
    def heartbeat(self, state: str, theta: float) -> None:
        self._publish(
            "heartbeat",
            {
                "station_id": self.code,
                "status": "online",
                "mechanism": "disc",
                "state": state,
                "theta_deg": theta,
                "uptime_s": 0,
            },
            retain=True,
        )
        log.info("[STATION] heartbeat online state=%s theta=%.0f", state, theta)

    def state(self, operation_id: str, state: str, theta: float, **extra) -> None:
        payload = {
            "station_id": self.code,
            "operation_id": operation_id,
            "event": "state_changed",
            "state": state,
            "theta_deg": theta,
            "mechanism": "disc",
            **extra,
        }
        self._publish("event", payload)
        log.info("[STATE] %s (theta=%.0f) op=%s", state, theta, operation_id)
        time.sleep(self.step_delay)

    def telemetry(self, operation_id: str, theta: float, state: str) -> None:
        self._publish(
            "sensor",
            {
                "station_id": self.code,
                "mechanism": "disc",
                "state": state,
                "theta_deg": theta,
                "fill_pct": list(self.fill_pct),
                "operation_id": operation_id,
                "timestamp": int(time.time() * 1000),
            },
        )

    # -- waits ------------------------------------------------------------------
    def wait_capture_request(self, timeout: float = 20.0) -> dict:
        deadline = time.time() + timeout
        while time.time() < deadline:
            if self._capture_request is not None:
                payload, self._capture_request = self._capture_request, None
                return payload
            time.sleep(0.1)
        raise SystemExit("timed out waiting for the backend's capture_request")

    def wait_classify_result(self, operation_id: str, timeout: float = 15.0) -> dict:
        deadline = time.time() + timeout
        while time.time() < deadline:
            result = self._classify_result
            if result is not None and result.get("operation_id") == operation_id:
                self._classify_result = None
                return result
            time.sleep(0.05)
        raise SystemExit(
            f"timed out waiting for classify_result op={operation_id} — "
            "is station-bridge running with BRIDGE_FRAME_SOURCE=file?"
        )

    # -- one full sort cycle ------------------------------------------------------
    def run_cycle(
        self,
        api: Api,
        operation_id: str,
        user_id: str,
        frame: Path,
        bridge_frame_path: Path,
        station_key: str,
        expected_material: str,
        weight_grams: float,
    ) -> dict:
        log.info("=" * 72)
        log.info("[CYCLE] op=%s — item presented: %s (frame %s, %.1f g)",
                 operation_id, expected_material, frame.name, weight_grams)

        # Serve this deposit's frame to the classify bridge BEFORE CAPTURE:
        # the bridge reads its file source fresh on every request.
        shutil.copyfile(frame, bridge_frame_path)
        log.info("[CYCLE] bridge frame set to %s", frame.name)

        theta = HOME_THETA_DEG
        self.state(operation_id, "OPEN_HATCH", theta)
        self.state(operation_id, "ITEM_PRESENT", theta)
        self.state(operation_id, "CLOSE_HATCH", theta)

        # CAPTURE — the disc contract: ask over MQTT, the laptop bridge
        # answers with the ai-service's real classification.
        self.state(operation_id, "CAPTURE", theta)
        t0 = time.perf_counter()
        self._publish(
            "event",
            {
                "station_id": self.code,
                "operation_id": operation_id,
                "event": "classify_request",
                "mechanism": "disc",
            },
        )
        log.info("[MQTT] >> classify_request op=%s", operation_id)
        result = self.wait_classify_result(operation_id)
        elapsed_ms = (time.perf_counter() - t0) * 1000
        model_class = result.get("class")
        conf = float(result.get("conf") or 0.0)
        if not model_class or result.get("gate") == "hold":
            raise SystemExit(
                f"classification did not produce a class: {result} — "
                "the station would REJECT_HOLD here; aborting the run."
            )
        log.info("[CLASSIFY] bridge/ai-service: class=%s conf=%.4f in %.0f ms",
                 model_class, conf, elapsed_ms)
        if model_class != expected_material:
            log.warning(
                "[CLASSIFY] model said %s, the presented item was %s — "
                "continuing with the MODEL's class (it is the authority).",
                model_class, expected_material,
            )

        # Backend authority: upload the same frame on the station-camera
        # contract so the backend attaches its classification + routing +
        # points to the session and issues the route command.
        capture = api.upload_capture(operation_id, self.code, station_key, frame)
        log.info(
            "[BACKEND] capture -> class=%s position=%s potential_points=%s status=%s",
            capture.get("predicted_class"), capture.get("expected_position"),
            capture.get("potential_points"), capture.get("status"),
        )

        sector = CLASS_TO_SECTOR[model_class]
        target_bin = sector + 1
        if int(capture.get("expected_position") or 0) != target_bin:
            raise SystemExit(
                f"routing mismatch: backend routed {model_class} to position "
                f"{capture.get('expected_position')} but the DISC bin for "
                f"{model_class} is {target_bin}. Align routing_policies with "
                "the disc layout (SIMULATOR.md) — refusing to fake the drop."
            )

        # CONFIRM gate (docs/06: conf < 0.50 -> REJECT_HOLD).
        self.state(operation_id, "CONFIRM", theta, **{"class": model_class, "conf": conf})
        if conf < 0.50:
            raise SystemExit(f"confidence {conf:.2f} below the 0.50 gate — REJECT_HOLD")

        # Position the disc: dep pose for the sector, then the universal
        # drop pose theta = 0.
        dep_theta = theta_dep(sector)
        self.state(operation_id, "GOTO_DEP", dep_theta, sector=sector)
        self.telemetry(operation_id, dep_theta, "GOTO_DEP")
        self.state(operation_id, "GOTO_DROP", DROP_THETA_DEG, sector=sector)
        self.state(operation_id, "RELEASE", DROP_THETA_DEG, sector=sector)
        self.state(operation_id, "DROP_CONFIRM", DROP_THETA_DEG, sector=sector)

        # Simulated fill sensor: the target bin rose with this deposit.
        self.fill_pct[sector] = round(self.fill_pct[sector] + 1.5, 1)

        # LOG — the terminal deposit_result (firmware fields + the weight
        # companions the backend contract validates; weight is the stated
        # simulation input from the run table).
        terminal = {
            "station_id": self.code,
            "operation_id": operation_id,
            "event": "deposit_result",
            "status": "confirmed",
            "mechanism": "disc",
            "user_id": user_id,
            "class": model_class,
            "conf": round(conf, 4),
            "sector": sector,
            "bin": target_bin,
            "drop_confirmed": True,
            "fill_pct": list(self.fill_pct),
            "actual_position": target_bin,
            "mechanism_position": target_bin,
            "beam_event_seen": True,
            "mechanical_confirmed": True,
            "weight_grams": weight_grams,
            "weight_stable": True,
            "timestamp": datetime.now(timezone.utc).isoformat(),
        }
        self._publish("event", terminal)
        log.info("[MQTT] >> deposit_result %s", json.dumps(terminal))
        self.state(operation_id, "SETTLE", HOME_THETA_DEG)
        self.state(operation_id, "IDLE", HOME_THETA_DEG)
        return {"class": model_class, "conf": conf, "bin": target_bin,
                "weight_grams": weight_grams}


# ---------------------------------------------------------------------------
# Main run: 3 deposits for one real user, verified against the backend API
# ---------------------------------------------------------------------------
def main() -> int:
    parser = argparse.ArgumentParser(
        description="Simulate a full SCWT disc-station deposit operation "
        "(3 deposits) against the real EcoLoop stack."
    )
    parser.add_argument("--broker-host", default=os.environ.get("SIM_MQTT_HOST", "127.0.0.1"))
    parser.add_argument("--broker-port", type=int, default=int(os.environ.get("SIM_MQTT_PORT", "1884")))
    parser.add_argument("--mqtt-user", default=os.environ.get("SIM_MQTT_USER", "backend"))
    parser.add_argument("--mqtt-password", default=os.environ.get("SIM_MQTT_PASSWORD", os.environ.get("MQTT_PASSWORD", "")))
    parser.add_argument("--topic-prefix", default=os.environ.get("SIM_TOPIC_PREFIX", "ecoloop/stations"))
    parser.add_argument("--station-code", default="ST-001")
    parser.add_argument("--station-id", default="st-001")
    parser.add_argument("--api-base", default=os.environ.get("SIM_API_BASE", "http://127.0.0.1:8080/api/v1"))
    parser.add_argument("--station-key", default=os.environ.get("STATION_API_KEY", "dev-station-key"))
    parser.add_argument("--email", default=os.environ.get("SIM_USER_EMAIL", "sim.user@ecoloop.app"))
    parser.add_argument("--password", default=os.environ.get("SIM_USER_PASSWORD", ""))
    parser.add_argument("--name", default="Sim User")
    parser.add_argument("--faculty-id", default="ENGINEERING")
    parser.add_argument("--register", action="store_true",
                        help="register the user first (409 = already exists)")
    parser.add_argument("--frame-dir", type=Path, default=Path.home() / "sim-images",
                        help="directory holding the per-material frame files")
    parser.add_argument("--bridge-frame-path", type=Path, default=Path.home() / "sim-images" / "current.png",
                        help="the bridge's BRIDGE_IMAGE_PATH; overwritten per deposit")
    parser.add_argument("--step-delay", type=float, default=0.4,
                        help="seconds between state events (default 0.4)")
    args = parser.parse_args()
    if not args.password:
        parser.error("--password (or SIM_USER_PASSWORD) is required")

    logging.basicConfig(
        level=logging.INFO,
        format="%(asctime)s %(levelname)s %(name)s: %(message)s",
    )

    frames = {}
    for material, filename, _w in DEPOSITS:
        path = args.frame_dir / filename
        if not path.is_file():
            parser.error(f"frame for {material} not found: {path}")
        frames[material] = path

    api = Api(args.api_base)
    if args.register:
        api.register(args.name, args.email, args.password, args.faculty_id)
    user = api.login(args.email, args.password)
    user_id = user["id"]
    before = api.me()
    log.info("[API] points BEFORE: %s", before["points"])

    station = DiscStation(args)
    station.connect(args.broker_host, args.broker_port)
    time.sleep(0.5)  # let the subscription settle before sessions are created

    results = []
    try:
        for material, _filename, weight in DEPOSITS:
            # The user opens a deposit session in the app (here: the same
            # call over the API, with the user's real token). The backend
            # publishes capture_request; the station runs the cycle.
            session = api.create_session(args.station_id)
            operation_id = session["operation_id"]
            log.info("[API] session created op=%s status=%s",
                     operation_id, session.get("status"))
            station.wait_capture_request()
            outcome = station.run_cycle(
                api, operation_id, user_id, frames[material],
                args.bridge_frame_path, args.station_key, material, weight,
            )
            # The backend is the authority: poll its serialized deposit.
            deadline = time.time() + 20.0
            deposit = {}
            while time.time() < deadline:
                deposit = api.get_deposit(operation_id)
                if deposit["status"] in ("confirmed", "rejected", "expired", "cancelled"):
                    break
                time.sleep(0.5)
            log.info("[BACKEND] op=%s final status=%s points_awarded=%s reject=%s",
                     operation_id, deposit.get("status"),
                     deposit.get("points_awarded"), deposit.get("reject_reason"))
            if deposit.get("status") != "confirmed":
                raise SystemExit(
                    f"deposit {operation_id} was not confirmed: {deposit}"
                )
            outcome["operation_id"] = operation_id
            outcome["points_awarded"] = deposit["points_awarded"]
            results.append(outcome)
    finally:
        station.stop()

    after = api.me()
    history = api.history()
    log.info("=" * 72)
    log.info("[SUMMARY] points BEFORE=%s AFTER=%s (delta %+d)",
             before["points"], after["points"], after["points"] - before["points"])
    for r in results:
        log.info(
            "[SUMMARY] %s -> class=%s conf=%.4f bin=%d weight=%.1fg points=%+d op=%s",
            "deposit", r["class"], r["conf"], r["bin"], r["weight_grams"],
            r["points_awarded"], r["operation_id"],
        )
    log.info("[SUMMARY] backend history total=%s items=%s",
             history.get("total"), len(history.get("items", [])))
    expected_delta = sum(r["points_awarded"] for r in results)
    if after["points"] - before["points"] != expected_delta:
        log.warning(
            "[SUMMARY] points delta %d != sum of deposit awards %d — the "
            "difference is backend-side (e.g. a challenge bonus); see the "
            "backend log for [POINTS] lines.",
            after["points"] - before["points"], expected_delta,
        )
    return 0


if __name__ == "__main__":
    sys.exit(main())
