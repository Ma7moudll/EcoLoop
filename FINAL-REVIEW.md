# EcoLoop — Final Review (branch `complete-ecoloop` @ 20a3277)

Date: 2026-12-02. Working copy: `~/workspace/ecoloop-final-check` (fresh clone of the
pushed branch; trained `model.onnx` + TrashNet `data/` copied in from the completion
workspace because both are gitignored by design). Firmware fixes from Part B are in
this working copy only — **not committed, not pushed** — and are listed in §6.

---

## 1. Part A — every suite re-run on this exact branch state

| Suite | Result | Notes |
|---|---|---|
| Backend pytest | **188 passed, 12 skipped** | identical to completion run |
| AI-service pytest | **85 passed, 1 skipped, 1 failed** | the 1 failure is exactly the known one (below) |
| Hardware-simulator pytest | **35 passed** | re-run again after firmware fixes: 35 passed |
| Mobile `flutter analyze` | **0 errors, 0 warnings**, 41 info | all 41 info are the new SDK's `material.dart` deprecation notices |
| Mobile `flutter test` | **47 passed, 0 failed** | |
| Firmware `pio run -d firmware/rotary-v2` | **SUCCESS** — RAM 9.0 %, Flash 32.7 % (as-pushed). After Part B fixes: **SUCCESS** — RAM 15.9 %, Flash 76.7 % (the WiFi station stack is now actually linked; see F1) | |

**The one known AI failure — confirmed, and it is the only failure anywhere:**
`tests/test_real_security.py::TestRealOpenSet::test_uniform_noise_stays_below_high_threshold`
— the retrained model scores uniform noise at **0.8045** vs the 0.80 threshold
(original MPS-trained artifact passed). The test was not edited or weakened.
This remains Mahmoud's open-set margin decision (accept + document / recalibrate /
retrain with another seed).

Note on AI counts: in a bare clone (no gitignored data) the suite reads
82 passed / 4 skipped / 1 failed — the 3 extra skips are TrashNet-dataset tests
and 1 pilot-split test, all skipping on missing gitignored data, exactly as
designed. With `data/` present the counts are 85 / 1 / 1 as tabled.

**Part A code changes: none.** No new failures appeared, so nothing needed fixing.

---

## 2. Part B — firmware deep review (`firmware/rotary-v2`, 840 lines)

The firmware is small and well layered (MQTT → FSM → RotaryController → driver),
with a proper FSM whose transitions match the shared lifecycle, a shortest-path
bin map identical to the simulator's Python mirror (0/90/180/270°, 200 steps × 16
microstepping × 1.0 gear), move/homing timeouts, and a progress watchdog.
Against that good base, the review found **eight genuine defects**, six of them
release-blocking for a physical build. All eight are fixed in this working copy
(§6) except F7/F8, which are reported, not patched.

### Release-blocking defects (fixed)

- **F1 — WiFi is never joined.** `WIFI_SSID`/`WIFI_PASS` exist in `config.h` but
  nothing anywhere called `WiFi.begin()`; `MqttStationLayer::begin()` went
  straight to `mqtt_.connect()`. As pushed, the station could never reach the
  broker at all. Telling evidence: adding the WiFi join raised Flash from
  32.7 % → 76.7 % — the station-mode WiFi stack was never even linked.
  *Fix:* bounded (15 s) WiFi join at the top of `MqttStationLayer::begin()`.
- **F2 — MQTT username is literally `station-`.** `config.h` says
  `MQTT_USER = "station-"` with the comment "+ STATION_CODE at runtime", but no
  code ever concatenated it. The broker ACL (`infra/mosquitto/acl`) authorises
  `station-ST-001`; the firmware would have been refused. *Fix:* username built
  as `MQTT_USER + STATION_CODE` at both call sites (setup + reconnect).
- **F3 — Stepper speed/acceleration are in the wrong units.** AccelStepper takes
  steps/sec, but the controller passed degrees/sec values (300 max speed,
  1000 accel, 60 homing). At 3 200 steps/rev the real slew was 33.75 °/s, not
  300 °/s; a worst-case 180° move would have taken ≈5.5 s against the 6 s move
  timeout (marginal JAMMED), and a homing seek at 6.75 °/s could only sweep
  ≈81° inside the 12 s homing timeout. *Fix:* all speeds/accelerations now
  converted through `stepsPerDeg()` derived from the BinMap.
- **F4 — Homing never completes.** On Hall hit, the old `tick()` re-zeroed the
  position on *every* tick while the magnet was still over the sensor,
  restarted the back-off move each time, and had no completion path for the
  back-off: once the move finished, the HOMING branch saw `speed()==0` for
  500 ms and called `emergencyStop()`. `homed_` could never become true, so
  `routeToPosition()` (which requires homed) would refuse every route, and
  boot homing in `setup()` would end in the safe-state loop. *Fix:* homing is
  now an explicit 3-phase sequence — seek → back-off 3° (Hall ignored) →
  return to 0° → `finishMotion(true)` — exactly the sequence documented in
  `docs/rotary-v2.md` §4, each phase time-bounded.
- **F5 — IR beam pin conflicts with a load-cell pin.** The beam was read via
  `digitalRead(PIN_HOME_HALL + 1)` = GPIO35, which `config.h` simultaneously
  assigned to HX711 DOUT #2. The beam would have read load-cell data.
  `docs/rotary-v2.md` §6 already documents the resolution ("final map:
  16, 17, 36, 39 — beam moved off 35" is inverted there: the beam keeps 35 and
  the DOUTs move), but the code never applied it. *Fix:* `PIN_BEAM = 35`
  defined explicitly, `PIN_HX_DOUT = {16, 17, 36, 39}`, `pinMode(PIN_BEAM, …)`
  in `setup()`, beam read via `PIN_BEAM`.
- **F6 — `weight_grams` semantics were wrong, and the baseline was taken after
  the drop.** `publishResult()` re-read the *absolute* bin weight and sent
  that; the backend validates `weight_grams` as the deposited amount
  (`deposit_service.py`: `weight < min_deposit_weight_grams` → underweight;
  the value is stored and awarded as the deposit's weight), and the simulator
  sends the item delta (18.4 g). Worse, the "pre-deposit" baseline was read in
  MEASURING — *after* DETECTING had already seen the item fall — so the delta
  would have been ≈0 g and virtually every real deposit would have reported
  `underweight`. *Fix:* baseline captured at READY_FOR_DEPOSIT (before
  DETECTING); the measured delta is stored and published.

### Non-blocking defects (fixed)

- **F7a — Fill-level telemetry was dead code.** The four VL53L1X sensors were
  initialised in `setup()` but `readFillPercent()` was never called and
  `publishSensor()` never invoked, although `docs/rotary-v2.md` §8 says fill
  is published in telemetry. `readFillPercent()` also had a real bug:
  `constrain(mm/BIN_DEPTH_MM, 0, BIN_DEPTH_MM)` (upper bound 250 instead of
  1.0) could produce negative percentages wrapped into `uint8_t`. *Fix:*
  constrain bound corrected to 1.0; fill percentages + mechanism position now
  published on `/sensor` with each heartbeat.
- **F7b — `config.h` was not actually the single source of truth.**
  `RotaryController` carried its own hardcoded duplicates of
  MAX_DEG_PER_SEC / ACCEL / MOVE_TIMEOUT / HOMING_TIMEOUT / HOME_BACKOFF and
  ignored `HOME_SEEK_DIR_CCW`; editing `config.h` would have changed nothing.
  *Fix:* the controller now initialises every motion constant from `config.h`
  and honours the seek-direction flag.

### Reported, not patched (need a decision or a bigger change)

- **F8 — The documented CAL serial calibration mode does not exist.**
  `firmware/rotary-v2/README.md` and `docs/rotary-v2.md` §10 describe a full
  `CAL\n` command set (`home`, `cw`, `ccw`, `zero`, `goto`, `sensors`, `load`,
  `pos`, `quit`) gated by the BOOT button; there is no serial command handling
  anywhere in the firmware, and `enterSafeState()` says "clears via CAL serial
  mode" — a recovery path that isn't there. Implementing it is a feature, not
  a patch; until it exists, calibration = edit `config.h` + reflash, and
  safe-state recovery = power-cycle after clearing the fault.
- **F9 — Blocking MQTT reconnect defeats the §20 safe state.** Main `loop()`
  calls `mqttLayer.loop()` first; on disconnect, `reconnect()` blocks in a
  `while` loop, so `rotary.tick()` and the "MQTT lost while moving →
  emergencyStop" check never run during an outage. The stepper simply stops
  being stepped (driver stays energised). Making reconnect non-blocking is an
  architecture change to the MQTT layer — flagged, not restructured here.
- **F10 — Unimplemented guards/constants.** `MAX_WASTE_KG_PER_BIN` (overload
  guard) is defined but never used. Firmware idempotency remembers only the
  *last* operation id (simulator: in-flight set + last 64 completed) — a
  redelivered route for an older operation after a different one ran would
  re-execute; the backend's duplicate-terminal protection still prevents
  double points, so impact is a repeated physical cycle, not double credit.
- **F11 — Placeholder calibration presented as measured.**
  `LC_CALIBRATION[4] = {402.6, 398.1, 405.0, 400.3}` — four suspiciously
  precise per-bin factors for hardware that has never existed. These are
  nominal placeholders and **must** be measured per bin on assembly day (§5).
  Credentials in `config.h` (`WIFI_PASS`/`MQTT_PASS` = `"change-me"`,
  `MQTT_HOST = 192.168.1.10`) are explicit placeholders — correct as shipped,
  but they are compile-time secrets by design; the SCWT design (below)
  explicitly requires no secrets in firmware.
- **F12 — Timestamp format.** Firmware sends `timestamp` as `millis()`
  integer; contract/simulator use ISO-8601 UTC strings. The backend does not
  parse the terminal-event timestamp for validation, so this is cosmetic —
  but it is a contract-visible difference.

### Contract consistency (firmware ↔ simulator ↔ contract doc ↔ backend)

**Verdict: topics, station identity and auth model match; payload semantics
had one critical mismatch (F6, fixed); three minor mismatches remain (F10,
F12, and the doc item below).** Evidence:

| Aspect | Verdict | Evidence |
|---|---|---|
| Topic tree `ecoloop/stations/{code}/…` | ✅ match | firmware `mqtt_station.cpp`, simulator `config.py::topic()`, backend subscribes `prefix/+/{event,sensor,state,heartbeat}` (`client.py:130-134`), publishes `…/command` QoS 1 |
| Station code `ST-001` | ✅ match | firmware `config.h`, simulator default, ACL block |
| MQTT username `station-ST-001` | ❌→fixed (F2) | ACL `infra/mosquitto/acl:15` vs old literal `station-` |
| Terminal fields (`status`, `actual_position`, `mechanism_position`, `weight_grams`, `weight_stable`, `beam_event_seen`, `mechanical_confirmed`) | ✅ names match | backend `deposit_service.py:407-417` reads exactly these; firmware `publishTerminal`, simulator `_terminal()` |
| `weight_grams` = deposit delta | ❌→fixed (F6) | backend validation `deposit_service.py:508-511`; simulator sends 18.4 g item weight |
| State machine names/transitions | ✅ match | firmware `station_fsm.cpp` allowed-table ≡ simulator `hardware/state_machine.py` ≡ contract §Machine states |
| Heartbeat payload | ✅ match | both send station_id/status/mechanism/state/mechanism_position/uptime_s; firmware retains, simulator does not (harmless) |
| `/state` topic | ⚠️ vestigial | contract table lists it and the backend subscribes, but **neither** firmware nor simulator publishes to it — both put `state_changed` on `/event`, which the backend handles. Doc table should drop the row or implementations should use it. |
| Contract doc example | ⚠️ stale | `docs/mqtt-contract.md` terminal example still shows legacy `"carriage_position"`; backend ignores that field and requires `mechanism_position` (a station sending only the legacy field would be rejected with mechanism_position=0). Firmware and simulator both send `mechanism_position` only. Doc example should be corrected. |
| Capture flow | ⚠️ by design split | `capture_request` is handled by the simulator's HTTP uploader (`camera.py`); the firmware's `onCaptureRequest` is an empty stub because the station camera is a separate module (docs/hardw
...[truncated 8537 chars]