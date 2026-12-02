# SCWT Rotary Disc Station — disc-v1 Firmware

**Scope:** ESP32 firmware for the SCWT 4-quadrant rotary **disc** station
(`firmware/disc-v1/`). Design source of truth: the SCWT design folder —
`01_SCWT_AUTHORITATIVE_VALUES.md` and `docs/01`–`docs/07` (mechanical spec
`docs/02`, electronics `docs/03`, software architecture `docs/04`, control
logic `docs/06`, fault matrix `docs/07`). This firmware implements the
**disc** mechanism only — not the EcoLoop rotary chute (`firmware/rotary-v2`)
and not the SCWT-repo carriage.

**Status:** compiles clean for `esp32dev` (PlatformIO). The physical station
has not been built; every prototype value from the design docs is a named
constant in `firmware/disc-v1/include/config.h`, tagged `[PRE]`.

---

## 1. Architecture — no Raspberry Pi

Architecture decision (Mahmoud, 2026-12-02): **there is no Pi in this
station.** The ESP32 is the only station controller; the AI runs on the
laptop (Mahmoud's MacBook) on the same LAN:

```
 Laptop (MacBook)                                   Station
 ┌──────────────────────────────────────┐          ┌────────────────────┐
 │ Mosquitto broker                     │  WiFi /  │ ESP32 DevKit v1    │
 │ EcoLoop backend (points authority)   │◄──MQTT──►│  disc-v1 firmware  │
 │ EcoLoop ai-service (ONNX model)      │          │  TB6600 → NEMA 23  │
 │ USB/web camera (station camera)      │          │  AS5600, Hall, IR, │
 └──────────────────────────────────────┘          │  4× JSN-SR04T, ... │
                                                    └────────────────────┘
```

- The ESP32 joins WiFi and MQTT directly, reusing the (fixed) rotary-v2
  patterns: bounded WiFi join, broker username `station-<STATION_CODE>`,
  LWT heartbeat, safe state if the broker drops mid-motion, idempotent
  operation handling.
- **Classification:** at the CAPTURE step the ESP32 publishes a
  `classify_request` on its MQTT `event` topic. A laptop-side responder
  (bridge over the existing ai-service; see §7 open items) captures the
  laptop camera frame, runs the ONNX model, and answers on the `command`
  topic with `classify_result` (class + confidence). The ESP32 applies the
  docs/06 gate itself: `conf < 0.50` → REJECT_HOLD.
- **Points:** the ESP32 never credits anything. Its LOG step publishes the
  `deposit_result` event; the backend validates and credits, exactly as
  with rotary-v2.

### Class → sector mapping (PROTOTYPE — read this)

Disc sectors are fixed by docs/02 §2.1: **0 Metal, 1 Wood, 2 Plastic,
3 Paper**. The laptop model (EcoLoop TrashNet ONNX) knows
`plastic / metal / paper / other` — **it has no wood class**. Until a
wood-capable model exists, the mapping in `config.h` is:

| Model class | Sector | Bin |
|---|---|---|
| metal | 0 (Metal) | 1 |
| **other** | **1 (Wood)** | **2** |
| plastic | 2 (Plastic) | 3 |
| paper | 3 (Paper) | 4 |

Routing "other" to the Wood sector is a deliberate, documented prototype
compromise — it is **not** a claim that other == wood. `classify_result`
may alternatively carry `class_id` in SCWT order (0=Metal, 1=Wood,
2=Plastic, 3=Paper), which maps to the same sectors by name.

---

## 2. Wiring / pin map

docs/03 assigns **no GPIOs**. Every pin below is therefore
**[ASSIGNMENT — verify at build]**, chosen to avoid ESP32 strapping pins
(0, 5, 12, 15) and the USB-serial pins (1, 3), and to keep timing-critical
signals on direct GPIO. Slow switch sensing sits on two PCF8574 I2C
expanders. The single source in code is `config.h`.

### Direct GPIO

| Signal | GPIO | Notes |
|---|---|---|
| TB6600 PUL (STEP) | 25 | |
| TB6600 DIR | 26 | positive steps must turn the disc CCW (theta +, docs/06 §1); flip `STEPPER_DIR_INVERTED` if the as-built wiring turns CW |
| TB6600 ENA | 27 | LOW = enabled |
| I2C SDA / SCL | 21 / 22 | AS5600, INA219, 2× PCF8574; 4.7 kΩ pull-ups (docs/03); 400 kHz |
| Flap solenoid MOSFET gates k=0..3 | 13, 14, 18, 19 | 12 V solenoids via MOSFET + flyback diode (docs/03 §2) |
| Hatch lock solenoid | 23 | energized = hatch open **[ASSIGNMENT]** |
| JSN-SR04T trigger k=0..3 | 32, 33, 16, 17 | |
| JSN-SR04T echo k=0..3 | 34, 35, 36, 39 | input-only pins; **echo is 5 V — fit a divider (e.g. 1 kΩ/2 kΩ) per line** |
| Onboard LED | 2 | link/heartbeat blink |

GPIO 4 is spare in this map.

### I2C devices

| Device | Addr | Notes |
|---|---|---|
| AS5600 encoder | 0x36 | fixed; magnet on the **motor** shaft (docs/03) — see §6 note |
| INA219 current sense | 0x40 | **[ASSIGNMENT]** A0/A1 jumpers; module shunt assumed 0.1 Ω `[PRE]` |
| PCF8574 #1 switches | 0x20 | **[ASSIGNMENT]** jumpers |
| PCF8574 #2 flaps/LED | 0x21 | **[ASSIGNMENT]** jumpers |
| DS3231 RTC, OLED | 0x68 / 0x3C | in docs/03 but **not driven by disc-v1** (bus space reserved) — §7 |

### PCF8574 #1 (all inputs, active LOW)

| Bit | Signal | Asserted meaning |
|---|---|---|
| 0 | Hall HOME | magnet at index → theta = 90° |
| 1 | Hatch interlock | LOW = hatch CLOSED |
| 2 | Door tamper | LOW = service door CLOSED |
| 3 | E-stop sense | LOW = e-stop PRESSED (the e-stop must also cut TB6600/solenoid power in hardware — firmware sensing is advisory only) |
| 4 | IR through-beam, intake plenum | LOW = beam blocked (item present) |
| 5 | IR through-beam, bin throat | LOW = beam blocked (item dropping) |
| 6–7 | spare | |

### PCF8574 #2

| Bit | Signal |
|---|---|
| 0–3 | Flap-return microswitches k=0..3 (LOW = flap closed/returned) |
| 4–6 | Status RGB LED R/G/B (output, sink: 0 = on) — green IDLE, blue busy, amber REJECT_HOLD, red FAULT |
| 7 | spare |

### Power (docs/03 §2, unchanged)

24 V PSU → TB6600 + 12 V buck (solenoids) + 5 V buck (ESP32, sensors).
E-stop / GFCI at install; star ground at the PSU; flyback diodes on all
inductive loads. TB6600 DIP: microstep **8**, current ~2.8 A `[PRE]` —
the 8000 steps/rev figure depends on the microstep DIP (see §5).

---

## 3. MQTT contract (disc station)

Topics mirror `docs/mqtt-contract.md` with the shared prefix
`ecoloop/stations` and station code `ST-001`:

| Topic | Dir | Payload |
|---|---|---|
| `…/{code}/command` | laptop → ESP32 | session / classify answer / attendant commands (below) |
| `…/{code}/event` | ESP32 → laptop | `state_changed`, `classify_request`, `fault`, `deposit_result` |
| `…/{code}/sensor` | ESP32 → laptop | telemetry every 60 s: `{theta_deg, state, fill_pct[4]}` |
| `…/{code}/heartbeat` | ESP32 → laptop | liveness, `mechanism: "disc"`, retained LWT `offline` |

### Commands in (`command` topic)

```json
{"command": "capture_request", "operation_id": "OP-…", "user_id": "…"}
```
Backend opened a deposit session → the ESP32 runs one sort cycle
(a repeated `operation_id` is ignored, contract §21).

```json
{"command": "classify_result", "operation_id": "OP-…",
 "class": "plastic", "conf": 0.87}
```
The laptop's answer to `classify_request`. Variants: `"class_id": 0..3`
(SCWT order) instead of `class`; `{"gate": "hold"}` or `"class": null`
for an empty capture (→ NO_OBJ / LOW_CONF path).

```json
{"command": "clear_hold", "operation_id": "OP-…"}   // attendant cleared a hold/fault
{"command": "abort", "operation_id": "OP-…"}        // abort cycle -> safe stop
```

### Events out (`event` topic)

```json
{"event": "classify_request", "station_id": "ST-001", "operation_id": "OP-…", "mechanism": "disc"}
{"event": "state_changed", "station_id": "ST-001", "operation_id": "OP-…", "state": "GOTO_DEP", "theta_deg": 90.0, "mechanism": "disc"}
{"event": "fault", "station_id": "ST-001", "operation_id": "OP-…", "code": "JAM", "severity": "critical", "detail": "…", "mechanism": "disc"}
```

The **LOG** event — SCWT authoritative §6 fields plus the backend-contract
companions the EcoLoop backend validates (points are credited by the
backend off `operation_id`, never by the station):

```json
{"event": "deposit_result", "station_id": "ST-001", "operation_id": "OP-…",
 "status": "confirmed", "mechanism": "disc",
 "user_id": "…", "class": "plastic", "conf": 0.87,
 "sector": 2, "bin": 3, "drop_confirmed": true,
 "fill_pct": [12.0, 40.5, 87.2, 3.0],
 "actual_position": 3, "mechanism_position": 3,
 "beam_event_seen": true, "mechanical_confirmed": true,
 "timestamp": 123456}
```

(`timestamp` is ms since boot until NTP sync is confirmed on the laptop
network — a known prototype limitation, see §7.)

Terminal events produced while the broker is down are ring-buffered
(8 deep) and flushed on reconnect (docs/07 #14 CLOUD).

---

## 4. State machine

States (docs/06 §5 names, docs/04 modes), one sort cycle:

```
BOOT → HOMING → IDLE ──capture_request──► OPEN_HATCH → ITEM_PRESENT
  → CLOSE_HATCH → CAPTURE → CONFIRM → GOTO_DEP → GOTO_DROP → RELEASE
  → DROP_CONFIRM → SETTLE (return HOME 90°) → LOG → IDLE
```

- **HOMING** — CCW seek at 45°/s until the Hall index (theta = 90°);
  20 s timeout. Runs at boot and as the *only* recovery exit from FAULT
  (docs/06 §6: direction reversal always via HOME after a fault).
- **OPEN_HATCH** — hatch solenoid energized; interlock must confirm OPEN
  within 1 s, else `HATCH`.
- **ITEM_PRESENT** — intake IR must block within 10 s, else `NO_DEPOSIT`
  (close hatch, retry once, then IDLE + alert).
- **CLOSE_HATCH** — interlock must confirm CLOSED within 1 s, else `HATCH`.
  The disc never moves unless the hatch is confirmed closed (docs/06 §6).
- **CAPTURE** — publishes `classify_request`; `classify_result` must
  arrive within 5 s, else `COMM_PI` (laptop ack timeout) → REJECT_HOLD.
- **CONFIRM** — empty capture → `NO_OBJ` → hold; `gate=hold` or
  conf < 0.50 → `LOW_CONF` → hold; target bin fill ≥ 97 % → `FILL_FULL`
  → hold; ≥ 85 % → `FILL_HIGH` → hold (docs/07 #15/#16: that class parks).
- **GOTO_DEP / GOTO_DROP / SETTLE** — trapezoid moves (below) with
  encoder sanity + verify and the jam guard. `JAM`: reverse 25°, re-HOME,
  retry once. `LOST_POS`: re-HOME, re-seek once. Then FAULT.
- **RELEASE** — guarded: flap solenoid k pulses only if the disc is
  stationary and within 2° of theta = 0 (docs/06 §6). Pulse
  `SOLENOID_PULSE_MS` `[PRE]`.
- **DROP_CONFIRM** — bin-throat IR toggle or a full flap cycle within
  3 s. No flap motion in 2 s → `FLAP` (stop at drop pose, attendant).
  No drop evidence in 3 s → `DROPNOCONF` (event logged with
  `drop_confirmed: false`; attendant verifies).
- **LOG** — fill snapshot of all 4 bins + `deposit_result` (above).
- **REJECT_HOLD** — item stays in the plenum, hatch closed, amber LED.
  Exit: `clear_hold` command, or `HOLD_TIMEOUT_MS` `[PRE]` → IDLE (the
  item is still in the plenum; the next ITEM_PRESENT sees it at once).
- **FAULT** — motor stopped, red LED. Exit only via HOME
  (`clear_hold` or serial `CLEAR`), door closed.
- **MAINT** — service door open while IDLE: serial jog (bounded ±45°),
  `HOME`, `STATUS`, `FILL`. Closing the door re-HOMEs to IDLE.

Safety paths evaluated every loop: e-stop sense → stop + `ESTOP`;
door opened mid-sort → stop + `DOOR`; broker loss while moving → stop +
`CLOUD`; brown-out reset at boot → `MAINS` reported once.

### Motion (docs/06 §2/§4, docs/09)

- Pose table: `theta_dep(k) = (45 − 90k) mod 360` → Metal 45°, Wood 315°,
  Plastic 225°, Paper 135°; drop always at theta = 0°; shortest-path
  moves (travel 45/45/135/135°). Verified by `host_check.py` (below).
- Drivetrain: 200 steps/rev × 8 microsteps × 1:5 planetary =
  **8000 steps/rev at the disc**.
- Profile: symmetric trapezoid, accel 8 rad/s², cruise 2.4 rad/s,
  settle 200 ms, then encoder verify within 1° (disc frame).
- Encoder safeguards: per-50 ms disc-frame delta must be < 6°
  (`ENCODER`); jam = motor current > 2.2 A sustained 500 ms (`JAM`).

### Host-side pose check

`python3 firmware/disc-v1/host_check.py` parses the constants out of
`config.h` and the formula out of `pose_map.cpp`, recomputes the table,
and compares it with docs/06 §2. **It proves the table written in the code
matches the document — not that the physical disc moves correctly.**

---

## 5. Assembly-day calibration list

Everything below is a named constant in `config.h`; none of it is
"measured" yet — the prototype build must confirm or replace each one.

1. **TB6600 DIP switches** — microstep = 8 (`MICROSTEPPING`), current
   ≈ 2.8 A (`DRIVER_CURRENT_SET_A`, docs/03 `[PRE]`). If the DIP differs,
   the 8000 steps/rev figure is wrong until `MICROSTEPPING` matches it.
2. **Steps/rev confirmation** — in MAINT, jog +45° nine times (or use
   repeated JOG) and confirm the disc makes exactly one revolution and
   returns to the Hall index; adjust `GEAR_RATIO` if the as-built
   planetary differs from 1:5.
3. **Direction** — positive steps must increase theta CCW
   (`STEPPER_DIR_INVERTED`).
4. **Hall index alignment** — the hub magnet must trip the Hall switch
   exactly at theta = 90°; homing repeatability check vs
   `ENCODER_VERIFY_TOL_DEG` (1°).
5. **Jam current threshold** — `JAM_CURRENT_A` (2.2 A): measure free-run
   cruise current and blocked-rotor current on the prototype (docs/09
   test spec) and set the threshold between them; also confirm the
   INA219 module variant (shunt `INA219_SHUNT_OHMS`, address 0x40).
6. **Encoder behaviour** — AS5600 magnet gap/strength (status MD bit);
   verify a 135° move passes the 1° verify with margin.
7. **Solenoid pulse width** — `SOLENOID_PULSE_MS` (500 ms default):
   shortest pulse that reliably trips the flap latch, per pocket.
8. **Hatch actuator** — confirm energized = open and the interlock switch
   polarity (LOW = closed) against the PCF8574 map.
9. **Fill levels** — measure each bin's true depth into `BIN_DEPTH_MM`;
   check JSN-SR04T readings against a tape at 25/50/85 % fill.
10. **Motion profile re-validation** — `PROFILE_ACCEL_RAD_S2` /
    `PROFILE_CRUISE_RAD_S` against the real inertia; see the 1.2 s
    budget note in §7.
11. **Network provisioning** — `WIFI_SSID/PASS`, `MQTT_HOST` = the
    laptop's LAN address, broker credentials (dev placeholders in
    `config.h` are not secrets to ship).

---

## 6. Design note — the encoder cannot be the absolute reference

docs/03 mounts the AS5600 on the **motor shaft**, and the gearbox is
1:5 — so the encoder wraps five times per disc revolution and cannot
distinguish theta from theta + 72°. disc-v1 therefore treats **step
tracking referenced to the Hall HOME index** as the position authority
(the same pattern as rotary-v2), and uses the encoder as a *relative*
verifier: per-sample deltas are accumulated during each move (per-50 ms
motion is < 36° of disc travel, so no sample is ambiguous) and the total
is checked against the commanded travel within 1°. If absolute disc
feedback is ever required, the encoder magnet must move to the disc
shaft — a hardware change, flagged here rather than silently assumed.

---

## 7. Open at build time (gaps and contradictions in the design docs)

1. **Sequence order (docs/06 §5 vs docs/01).** §5 lists `GOTO dep(k)`
   before `CAPTURE`, but k is the classification output. docs/01 §4/§7
   (the self-declared canonical flow) and docs/12 classify first, then
   position. disc-v1 implements docs/01's order with §5's states and
   deadlines.
2. **Indexing-time budget.** docs/06 §4 budgets ≤ 1.2 s for a worst-case
   move `[PRE]`, but its own profile (a = 8 rad/s², ω = 2.4 rad/s) needs
   ≈ 1.61 s for 180°. The documented profile values are implemented
   as-is; either the budget or the profile must change after prototype
   measurement (docs/09).
3. **Laptop classify responder.** The firmware publishes
   `classify_request` and waits for `classify_result`. The existing
   EcoLoop backend flow is HTTP-capture → `route`; a small laptop-side
   bridge (camera frame → ai-service → `classify_result` MQTT publish)
   is still needed on the software side. It is not part of this firmware.
4. **Flap actuator detail.** docs/02: under-deck solenoids trip a latch
   arm, one per bin opening; docs/03: 4× MOSFET-driven 12 V solenoids.
   disc-v1 pulses solenoid **k** (the target bin's) at the drop pose for
   `SOLENOID_PULSE_MS`. MOSFET board, opto-isolation and flyback details
   are build-time choices.
5. **E-stop fault code.** docs/03 mandates e-stop hardware; docs/07's
   matrix assigns it no code. disc-v1 reports `ESTOP` (an addition to
   the matrix, flagged here).
6. **`COMM_PI` name.** docs/07 #13 names the ack-timeout fault after the
   (now removed) Pi. The code name is kept canonical; in this build it
   means the laptop/AI-service ack timed out over MQTT.
7. **OLED + DS3231** (docs/03) are not driven in v1: field status is the
   RGB LED + serial MAINT + MQTT telemetry. Timestamps in events are
   uptime-ms until NTP is confirmed (the ESP32 attempts `configTime`
   against `NTP_SERVER` at boot; the wire field stays the rotary-v2
   contract's millisecond value).
8. **docs/09 radius.** docs/09's calculations use r = 0.31 m (the old
   Ø620 disc) while the aligned design is Ø640 — inertia/torque figures
   are `[PRE]` either way and must be re-measured on the prototype
   (open decision D2 from the competition-folder organization).
9. **PSU rating.** Authoritative values say 24 V 10 A; docs/03 names an
   LRS-100-24 (≈ 4.5 A). Firmware is indifferent; the build must pick
   one (open decision D3).
