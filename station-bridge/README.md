# Station bridge — laptop-side classify responder for the disc station

The SCWT disc ESP32 (`firmware/disc-v1`, contract in `docs/disc-v1.md` §3)
does not classify anything itself. At its CAPTURE state it publishes an
MQTT `classify_request` event and waits **≤ 5 s** for a `classify_result`
command. This small Python service is the laptop side of that exchange:

```
ESP32 ──classify_request──► broker ──► station-bridge ──frame──► ai-service /predict
ESP32 ◄─classify_result─── broker ◄── station-bridge ◄─class+conf─┘
```

* Topics (exactly as the firmware): requests on
  `ecoloop/stations/{code}/event`, answers on
  `ecoloop/stations/{code}/command`, correlated by `operation_id`.
* The model class is passed through unchanged
  (`plastic` / `metal` / `paper` / `other`); the firmware maps classes to
  disc sectors.
* Honest failure behaviour — the bridge never invents a class:
  * ai-service quality-gate rejection (HTTP 422 `NO_OBJECT` /
    `LOW_QUALITY` / `CORRUPT_IMAGE`) → `{"class": null}`, the firmware's
    documented empty-capture outcome (hold).
  * No frame (camera missing, file missing) or ai-service unreachable →
    `{"gate": "hold"}`, the firmware's documented hold outcome.

## Run it (on the laptop, next to the dev stack)

Start the stack first, from the repo root:

```bash
scripts/dev_up.sh        # broker :1884 (authenticated), ai-service :8051, backend :8080
```

`dev_up.sh` generates a per-run random broker password for the `backend`
identity. Give the bridge the same password via `MQTT_PASSWORD` (the
bridge also accepts `BRIDGE_MQTT_PASSWORD`). Then, in the repo venv:

```bash
# with a camera attached to the laptop:
MQTT_PASSWORD=<the dev_up password> \
BRIDGE_FRAME_SOURCE=camera BRIDGE_CAMERA_INDEX=0 \
.venv/bin/python station-bridge/bridge.py

# or, for bench testing without a camera, replay an image file:
MQTT_PASSWORD=<the dev_up password> \
BRIDGE_FRAME_SOURCE=file \
BRIDGE_IMAGE_PATH=ai-service/tests/fixtures/high_conf_plastic.png \
.venv/bin/python station-bridge/bridge.py
```

## Environment

| Var | Default | Meaning |
|---|---|---|
| `BRIDGE_MQTT_HOST` | `127.0.0.1` | broker host |
| `BRIDGE_MQTT_PORT` | `1884` | broker port (repo dev stack) |
| `BRIDGE_MQTT_USER` | `backend` | broker user (repo dev identity) |
| `BRIDGE_MQTT_PASSWORD` | falls back to `MQTT_PASSWORD` | broker password |
| `BRIDGE_TOPIC_PREFIX` | `ecoloop/stations` | topic prefix (firmware contract) |
| `BRIDGE_AI_URL` | `http://127.0.0.1:8051` | ai-service base URL |
| `BRIDGE_AI_TIMEOUT_S` | `4.0` | predict timeout (firmware deadline is 5 s) |
| `BRIDGE_FRAME_SOURCE` | `file` | `file` or `camera` |
| `BRIDGE_IMAGE_PATH` | — | image for the `file` source (required there) |
| `BRIDGE_CAMERA_INDEX` | `0` | OpenCV camera index for the `camera` source |

The `camera` source needs OpenCV (`pip install opencv-python-headless`);
without it the bridge still runs and answers every request with the
honest `{"gate": "hold"}` outcome while logging why.

## Verification

See `VERIFICATION.md` in this folder for the recorded end-to-end run
(broker + real ai-service + bridge + a firmware-shaped request).
