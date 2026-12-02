# Station bridge — verification record

Run on this VM on 2026-12-02 against branch `complete-ecoloop`, with the
real ai-service model (`ai-service/models/model.onnx`, classifier=real).
All four scenarios below were executed live; outputs are quoted verbatim
(timestamps trimmed).

## Environment note — broker

The repo dev stack's broker is mosquitto (`scripts/dev_up.sh`, :1884,
authenticated). This VM had been replaced since the overnight run and
mosquitto was **not installed** on it; `apt-get` could not complete an
update through the egress proxy in reasonable time, so the broker used
here is **amqtt 0.12.2** (pip, in the repo venv) configured to match the
repo's dev-broker shape: listener `127.0.0.1:1884`, anonymous access
disabled, one password-authenticated user `backend` (argon2 password
file, password `bridge-dev-pass` — a throwaway credential for this run
only). The bridge itself only depends on standard MQTT
username/password auth + the contract topics, so the substitution does
not change what was proven about the bridge. On Mahmoud's Mac the real
mosquitto from `dev_up.sh` is the broker (verified in the Mac run).

ai-service was started exactly as `dev_up.sh` starts it:

```
PYTHONPATH=ai-service AI_SERVICE_CLASSIFIER=real \
AI_MODEL_PATH=ai-service/models/model.onnx \
.venv/bin/python -m uvicorn app.main:app --host 127.0.0.1 --port 8051
GET /health -> {"status":"ok","classifier":"real"}
POST /predict (high_conf_plastic.png) ->
{"predicted_class":"plastic","confidence":0.9983,"model":"real","elapsed_ms":49.05}
```

Bridge under test:

```
MQTT_PASSWORD=bridge-dev-pass BRIDGE_FRAME_SOURCE=file \
BRIDGE_IMAGE_PATH=ai-service/tests/fixtures/high_conf_plastic.png \
.venv/bin/python station-bridge/bridge.py
-> connected to 127.0.0.1:1884, subscribed to ecoloop/stations/+/event
```

The test client publishes the **exact firmware payload** from
`docs/disc-v1.md` §3 / `firmware/disc-v1/src/mqtt_station.cpp`:

```json
{"event": "classify_request", "station_id": "ST-001",
 "operation_id": "OP-…", "mechanism": "disc"}
```
to `ecoloop/stations/ST-001/event` and listens on
`ecoloop/stations/ST-001/command`, timing out at the firmware's 5 s
CAPTURE deadline.

## Results

### 1. Real classification (file source, plastic fixture) — PASS

```
classify_result after 89 ms: {"class": "plastic", "conf": 0.9983,
  "command": "classify_result", "operation_id": "OP-TEST-001"}
bridge log: op=OP-TEST-001 -> … (classified via
  file:high_conf_plastic.png, model=real) in 85 ms
```
Re-run against the final code (OP-TEST-006): **72 ms**, same class/conf.
Well inside the firmware's 5 s deadline; class passed through unchanged
from the ai-service (`predicted_class` → `class`, `confidence` → `conf`),
correlated by `operation_id`.

### 2. No frame available — PASS (honest hold)

Bridge restarted with `BRIDGE_IMAGE_PATH=/tmp/bridge-verify/does-not-exist.png`:

```
classify_result after 3 ms: {"gate": "hold",
  "detail": "no frame: image file not found: …",
  "command": "classify_result", "operation_id": "OP-TEST-002"}
```
`{"gate": "hold"}` is the firmware's documented hold outcome
(docs/disc-v1.md §3) — no class was fabricated.

### 3. AI quality-gate rejection — PASS (honest empty capture)

Bridge pointed at a blank 640×480 PNG; the ai-service gate rejects it
(HTTP 422, `LOW_QUALITY`):

```
classify_result after 26 ms: {"class": null,
  "detail": "ai gate: LOW_QUALITY",
  "command": "classify_result", "operation_id": "OP-TEST-003"}
```
`{"class": null}` is the firmware's documented empty-capture outcome
(NO_OBJ / LOW_CONF → REJECT_HOLD).

### 4. Camera source without OpenCV — PASS after a fix

First run (OP-TEST-004) exposed a real bug: the lazy `import cv2` in
`CameraFrameSource.get_frame()` sat outside the `FrameUnavailable`
conversion, so the ImportError escaped and **no reply was published**
(the station would have waited the full 5 s and raised COMM_PI).
Fixed by importing through `_open()` (which raises `FrameUnavailable`)
and adding a catch-all in the message handler that answers unexpected
errors with `{"gate": "hold", "detail": …}` instead of silence.
Re-run (OP-TEST-005):

```
classify_result after 2 ms: {"gate": "hold",
  "detail": "no frame: opencv (cv2) is not installed on this laptop — …",
  "command": "classify_result", "operation_id": "OP-TEST-005"}
```

## Also fixed during this pass

`httpx.Client` is created with `trust_env=False`: on this host the
`no_proxy` environment contains `[::1]` entries that httpx's URL parser
rejects (`InvalidURL: Invalid port: ':1]'`), which killed the bridge at
startup — the identical failure the hardware simulator hit during the
completion run (fixed there the same way). The bridge only ever talks
to a local ai-service, so env proxies must not apply.

## Not verified here

* A real camera frame (no camera/OpenCV on this VM) — the `camera`
  source is verified only down to its honest no-OpenCV outcome; on the
  laptop, `pip install opencv-python-headless` enables it.
* The physical ESP32 receiving the result (no hardware exists yet) —
  the reply shape is the one `firmware/disc-v1/src/main.cpp` parses
  (`command`, `operation_id`, `class`/`class_id`, `conf`, `gate`).
