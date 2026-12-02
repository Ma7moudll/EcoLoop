# SCWT Rotary Disc — On-Hand Parts Build (disc-onhand)

**Scope:** how Mahmoud's already-owned parts (bought for the **carriage**
design) map onto the **rotary disc** station, and the firmware variant
that runs on them: `firmware/disc-onhand/`. The design-faithful build
(NEMA 23 + TB6600 + 1:5 planetary + AS5600 + Hall + solenoids + 24 V) is
`firmware/disc-v1/` + `docs/disc-v1.md` and is **not changed** by this
document. Everything the two builds share — pose table, choreography,
MQTT contract, docs/07 fault codes — is identical; this document covers
only what the parts force to be different.

**Status:** compiles clean for `esp32dev` (PlatformIO): RAM 16.3 %,
Flash 80.1 %. Pose table + profile arithmetic verified by
`firmware/disc-onhand/host_check.py`. The physical station has not been
built; every prototype value is a named `[PRE]` constant in
`firmware/disc-onhand/include/config.h`.

---

## 1. Why this variant exists

Mahmoud's instruction (2026-12-02): the on-hand BOM below was bought for
the carriage design; **use these components in the rotary project, and
remove what the disc doesn't need.** So the disc keeps its mechanism and
its software contract, and the parts are re-roled onto it. Where a part
cannot do what the design assumed, the substitution is flagged with its
engineering cost — §3 (torque) and §5 (sensing) are the two that matter.

## 2. The mapping — every BOM line

His sheet (EGP prices as supplied; totals on the sheet: 6388 / 6798 EGP).
Status counts: **32 lines → 19 kept as-is, 5 adapted to a new role,
2 substituted (the drive pair), 6 removed.**

| # | Part (qty) | Status | Disc role / note |
|---|---|---|---|
| 1 | Ai Thinker AiPi-CAM ×1 | kept as-is | Station camera: serves frames to the laptop classify bridge, exactly as in disc-v1's architecture. Its own camera-board firmware is not part of either ESP32 build (open item, §7). |
| 2 | ESP32 DevKit 38-Pin ×1 | kept as-is | The station controller (the design's ESP32 DevKit v1 role). |
| 3 | ESP32 38-Pin Expansion Board ×1 | kept as-is | Screw-terminal breakout — strongly recommended here: the pin map (§4) uses nearly every GPIO. |
| 4 | 10 kg Load Cell ×4 | **adapted** | **New role:** one under each *stationary* bin = per-bin deposit weight verification. The disc design had dropped load cells (docs/03 verifies deposits by presence sensing instead); because this build's bins are stationary, the cells can come back as a verification layer. See §5. |
| 5 | HX711 Module ×4 | **adapted** | One per load cell; shared-SCK wiring (§4); real CAL mode (§6). |
| 6 | HC-SR04 Ultrasonic ×4 | kept as-is | Bin fill level, one per bin — takes the design's JSN-SR04T role. **Caveat:** the HC-SR04 is *not* waterproof (the JSN-SR04T is); bins must stay dry and the sensor faces must be protected from waste splashes. |
| 7 | VL53L0X ToF ×1 | **adapted** | Intake presence — replaces the design's IR through-beam across the funnel throat. |
| 8 | NEMA17 Stepper ×1 | **substituted** | Replaces NEMA 23 + 1:5 planetary. **Direct drive** — the build's #1 risk, §3. |
| 9 | T8 Lead Screw + Nut ×1 | **removed** | Carriage-only (linear axis). Surplus — keep for the carriage project. |
| 10 | 8 mm Linear Shaft ×1 m | **removed** | Carriage-only. Surplus. |
| 11 | Linear Bearing Block ×2 | **removed** | Carriage-only. Surplus. |
| 12 | Flexible Coupler 5×8 mm | **removed** | Carriage-only (the disc couples motor→hub directly; if the as-built hub needs a coupler, this 5×8 fits a NEMA 17 shaft — note it as a possible mechanical spare, not wired into the design). |
| 13 | Limit Switch ×2 | kept as-is | #1 = **HOME index**: a flag on the disc hub trips it at θ = 90° (replaces the design's Hall switch). #2 = spare. |
| 14 | A4988 Driver ×1 | **substituted** | Replaces the TB6600. 1/16 microstepping (MS1–MS3 HIGH) → 3200 steps/rev direct. |
| 15 | A4988 Heatsink ×1 | kept as-is | Fitted — the A4988 needs it at NEMA 17 currents (§3, current note). |
| 16 | KY-032 IR Object Sensor ×4 | **adapted** | Drop confirmation, one at each bin throat (replaces the design's throat IR pair / flap-return microswitches as the drop evidence). |
| 17 | MG996R Servo ×2 | **adapted** | Replace **all five** design solenoids: servo A = stationary flap-release arm at the θ = 0° drop position (trips whichever pocket's flap latch is aligned there); servo B = intake hatch lock (replaces the hatch solenoid). |
| 18 | 12 V 10 A Switching PSU ×1 | kept as-is | The whole station becomes **12 V-based** (§4 power) — replaces the design's 24 V PSU. This also closes disc-v1's open D3 question *for this build only* (no 24 V anything remains). |
| 19 | 12V→5V 5 A Buck Converter ×1 | kept as-is | 5 V rail: ESP32, both servos, all sensors. |
| 20 | 10 A DC Fuse + Holder ×1 | kept as-is | On the PSU output, before the distribution split. |
| 21 | Emergency Stop Switch ×1 | kept as-is | Hardware: cuts A4988 + servo power. Firmware: aux-contact sense on GPIO 0 (§4) → `ESTOP` fault (docs/07 assigns e-stop no code; the addition is flagged, as in disc-v1). |
| 22 | DC Power Switch ×1 | kept as-is | Main 12 V switch. |
| 23 | Terminal Block Set | kept as-is | Power distribution. |
| 24 | JST Connector Kit | kept as-is | Sensor harnesses. |
| 25 | Dupont Connector Kit | kept as-is | Signal wiring. |
| 26 | Screw Terminal Kit | kept as-is | With the expansion board. |
| 27 | Silicone Wire Set | kept as-is | Wiring. |
| 28 | M3/M4 Screws + Nuts + Washers Kit | kept as-is | Assembly. |
| 29 | Cable Ties ×1 pack | kept as-is | Cable management. |
| 30 | Iris Mechanism ×1 (manufactured) | **removed** | Carriage-only (the carriage's deposit gate). The disc's pockets + flap latches do this job. Surplus. |
| 31 | Drop Tube / Chamber ×1 (manufactured) | **removed** | Carriage-only. **Optional reuse:** if its bore fits the Ø150 intake, it can serve as the intake funnel under the hatch — a mechanical fit check at build, not assumed. |
| 32 | Sensor Mounts ×4 (manufactured) | kept as-is | HC-SR04 / KY-032 mounts at the bins. |

**Removed (carriage surplus, 6 lines):** T8 lead screw + nut, linear
shaft, 2× bearing blocks, flexible coupler, iris mechanism, drop
tube/chamber. Nothing else is removed — in particular the load cells,
which the disc design had excluded, come *back* because the bins are
stationary in this build.

**Design parts NOT in his BOM and therefore absent from this build:**
AS5600 encoder, INA219 current sensor, PCF8574 expanders, Hall switch,
JSN-SR04T, 4× flap solenoids + hatch solenoid, 24 V PSU, TB6600,
NEMA 23, 1:5 planetary. §5 states what each absence costs.

---

## 3. The drive substitution — torque arithmetic and the #1 risk

**This is the build's #1 mechanical risk, stated plainly:** a NEMA 17
direct-driving the Ø640 disc is marginal. The firmware ships a reduced
motion profile sized to fit the motor; if the bench test shows stalls,
the fix is mechanical (the disc-v1 drivetrain), not a firmware tweak.

The numbers (inertia from docs/09, which uses r = 0.31 m — itself
`[PRE]`, open decision D2; re-measure on the prototype):

- Disc inertia **I ≈ 0.23 kg·m²** (docs/09).
- Design profile (disc-v1): α = 8 rad/s² → inertia torque
  **T = I·α = 1.84 N·m**, + friction ≈ **1.94 N·m** — that is what the
  NEMA 23 + 1:5 planetary delivers, and it is **~4× a NEMA 17's entire
  holding torque (0.4–0.6 N·m)**. The design profile cannot run on this
  motor at any microstepping.
- **Shipped profile (disc-onhand):** α = 0.8 rad/s², cruise
  ω = 1.2 rad/s (both `PROFILE_*` constants, `[PRE]`).
  - Inertia torque: 0.23 × 0.8 = **0.184 N·m**
  - Friction allowance (hub bearing + flap drag): **0.10 N·m**
  - **Required ≈ 0.284 N·m** → ~29 % margin against the *weakest*
    NEMA 17 rating (0.4 N·m); ~53 % against a 0.6 N·m unit. At the
    disc's cruise speed the motor turns at ~11.5 rpm, where a stepper's
    dynamic torque is still close to its holding torque — the margin
    is real but not generous, and it evaporates if the real inertia or
    friction is higher than docs/09's estimate.
- **Index times at the shipped profile** (symmetric trapezoid,
  recomputed by `host_check.py` from the shipped constants; + 200 ms
  settle per move):

  | Move | Time |
  |---|---|
  | 45° | 1.98 s |
  | 90° | 2.80 s |
  | **135° (worst deposit→drop travel)** | **3.46 s** |
  | 180° | 4.12 s |

  **The docs' ≤ 1.2 s indexing budget is NOT met by this variant** —
  a full sort cycle carries roughly 8–11 s of disc motion. That is the
  price of the free motor; it is a throughput cost, not a correctness
  one.
- **A4988 current:** set Vref for the motor's rated phase current
  (typical NEMA 17: 1.2–1.7 A). An A4988 sustains ~1 A/phase without
  active cooling; with the BOM heatsink fitted, ~1.2 A is a sane
  ceiling (`DRIVER_CURRENT_SET_A`, documentation-only). Under-driving
  the motor eats the torque margin above — set Vref *before* judging
  stalls.
- **Upgrade path (clean):** NEMA 23 (2.2 N·m) + TB6600 + 1:5 planetary
  = `firmware/disc-v1`, unchanged. The station's MQTT contract, FSM and
  backend do not care which drivetrain is underneath; swapping is a
  hardware + firmware-folder change only.

## 4. Pin map and power

### Power (12 V architecture)

```
12 V 10 A PSU ── fuse 10 A ── DC switch ──┬─ A4988 VMOT (12 V) → NEMA 17
                                          ├─ buck 12→5 V 5 A ── ESP32 (5 V pin)
                                          │     ├─ MG996R x2 (servo rail)
                                          │     ├─ HC-SR04 x4, HX711 x4, KY-032*
                                          │     └─ VL53L0X module, AiPi-CAM
                                          └─ e-stop cuts A4988 + servo feeds
```
*KY-032 note: power the modules from 3.3 V if their DO level must be
3.3 V-safe on the as-built modules (slightly less IR range), or from
5 V with a divider — verify the module variant at build
(`KY_ACTIVE_LOW` in config.h covers the logic polarity).
MG996R stall current is ~2.5 A each: the 5 A buck is adequate for two
servos that never stall simultaneously by design (release arm and hatch
lock are never driven against a load at the same time in the FSM), but
do not power the servos from the ESP32's 5 V pin.
HC-SR04 echo is 5 V logic — fit a divider (e.g. 1 kΩ / 2 kΩ) per echo
line, exactly as disc-v1's doc says for the JSN-SR04T.

### GPIO map (all `[ASSIGNMENT — verify at build]`, single source: config.h)

The pin budget is this variant's tightest constraint. Two sharing
tricks make it fit without the design's PCF8574 expanders:

- **HX711 shared SCK:** all four modules share one clock line
  (GPIO 19). Any read clocks all four in lockstep at gain 128; each
  module presents its own conversion on its own DT. This works because
  the bogde driver always issues the same 25-pulse gain-128 sequence —
  the modules never desynchronise. DT lines use the input-only pins.
- **HC-SR04 shared TRIG + interrupt echoes:** one trigger (GPIO 32)
  fires all four sensors together; echoes are timestamped by ISRs.
  The sensors point into four separate enclosed bins, so simultaneous
  pinging is not a crosstalk problem in practice. Fill reads happen
  only while the disc is stationary.

| Signal | GPIO | Notes |
|---|---|---|
| A4988 STEP / DIR / EN | 25 / 26 / 27 | EN LOW = enabled |
| I2C SDA / SCL | 21 / 22 | VL53L0X only (400 kHz) |
| Servo A (release arm) / Servo B (hatch lock) | 13 / 14 | LEDC via ESP32Servo, 500–2400 µs |
| HC-SR04 TRIG (shared) | 32 | fires all 4 |
| HC-SR04 ECHO k=0..3 | 33, 16, 17, 18 | interrupt capture; 5 V → divider |
| HX711 SCK (shared) | 19 | clocks all 4 modules |
| HX711 DT k=0..3 | 34, 35, 36, 39 | input-only pins |
| KY-032 k=0..3 | 23, 4, 2, 5 | GPIO 2 is the DevKit LED pin — **the onboard LED is not available in this build** (status via MQTT + serial) |
| Limit switch (HOME index) | 15 | INPUT_PULLUP, contact to GND: LOW = flag present. GPIO 15 boots safely at either level. |
| Door switch | 12 | contact to GND when door CLOSED: LOW = closed. **GPIO 12 must idle LOW at boot** — a closed door gives exactly that; do not power up with the service door open. |
| E-stop aux sense | 0 | INPUT_PULLUP, contact to GND when PRESSED: LOW = pressed, idle HIGH. **GPIO 0 must idle HIGH at boot** — the un-pressed e-stop gives exactly that. Advisory only; the e-stop cuts power in hardware regardless. |

Strapping-pin warning (GPIO 0 / 12): the two rules above are wiring
requirements, not preferences. If the as-built switches can't guarantee
the boot levels, move those two senses to the spare limit switch's
terminals plan B: reassign in config.h *before* first power-up and
re-check this table.

## 5. What the missing design parts cost (stated, not hidden)

| Design part (disc-v1) | On-hand replacement | Cost |
|---|---|---|
| AS5600 encoder (relative verify, 1° post-move check, 6°/50 ms sanity) | **none** — step tracking + limit-switch index | Position is verified only when a move crosses or ends at HOME (controller cross-checks, INDEX_TOL_DEG = 3°). A stall on a move that neither crosses nor ends at HOME is **undetectable** in this variant. disc-v1's `ENCODER` fault code is defined on the wire but never fires here. |
| INA219 jam current sensing (> 2.2 A, 500 ms) | step-time watchdog (trapezoid time × 1.6 + 1.5 s) + HOME cross-checks | The watchdog catches hangs, not stalls; a probable stall surfaces as `JAM` only via a missed HOME index. Jam *detection* is degraded; the docs/07 #8 recovery (reverse 25°, re-HOME, retry once) is unchanged. |
| Hall HOME switch (via PCF8574) | limit switch on direct GPIO | Same function; mechanical switches bounce/wear — homing stops on first contact; expect slightly worse repeatability than the Hall index. Re-check index alignment at calibration (§6). |
| 4× flap solenoids + hatch solenoid | 2× MG996R servos (one stationary release arm for all pockets, one hatch lock) | Release is sequential-by-construction (only the pocket at θ = 0 can be tripped — which is the only pocket that ever needs tripping). Servo travel replaces the solenoid pulse: `SERVO_A_HOLD_MS`, angles `[PRE]`. **No hatch interlock switch exists**, so the `HATCH` fault cannot fire from feedback: OPEN/CLOSE_HATCH run on the servo travel allowance, and "the user opened the hatch" is proven by the VL53L0X seeing the item. This is a real safety-feedback reduction — the hatch is *locked* by servo B, but its state is commanded, not sensed. |
| IR through-beam (intake) | VL53L0X ToF | Equivalent presence function; ToF is fooled by very dark/angled surfaces at the margins — `VL53_PRESENT_MM` is `[PRE]` and must be tuned with real items. |
| JSN-SR04T (waterproof) | HC-SR04 | Not waterproof (see §2 #6). |
| PCF8574 expanders + RGB LED | direct GPIO | No status LED at all in this build (GPIO 2 is a KY-032); status via MQTT state events + serial console. |
| Load cells: *excluded by the disc design* | **restored**: 4× cells under the stationary bins | A gain, not a cost: every LOG event carries `weight_g` (delta for the target bin) and `weight_verified` (delta ≥ `MIN_DEPOSIT_G`). A KY-032 drop with no weight delta raises `DROPNOCONF` (info) — the two evidences cross-check each other. Only valid after CAL (§6); before calibration the factors are placeholders and weights are meaningless. |

Everything else is disc-v1, unchanged: the FSM states and deadlines
(docs/06 §5 in docs/01 order), the pose table (θ_dep(k) = 45 − 90k,
drop at 0°, HOME 90° — verified by `host_check.py` against the shipped
constants: 3200 steps/rev), the MQTT topics/payloads and idempotency,
the confidence gate (conf < 0.50 → REJECT_HOLD), fill gates
(85 % / 97 %), fault recovery only via HOME, the MAINS/CLOUD/ESTOP
safety paths, and the prototype class mapping (model "other" → Wood
sector k1, flagged in config.h exactly as in disc-v1).

## 6. Assembly-day calibration list

All named constants in `firmware/disc-onhand/include/config.h` unless
noted. None of these values is "measured" yet.

1. **A4988 microstep jumpers** — MS1/MS2/MS3 HIGH for 1/16
   (`MICROSTEPPING`). If the as-built setting differs, every angle is
   wrong until the constant matches.
2. **A4988 Vref** — set for the motor's rated phase current
   (`DRIVER_CURRENT_SET_A` ≈ 1.2 A ceiling with the heatsink); verify
   motor + driver temperatures after a 10-cycle run.
3. **Steps/rev confirmation** — in MAINT, jog +45° eight times and
   confirm exactly one revolution back at the index flag.
4. **Direction** — positive steps must increase θ CCW
   (`STEPPER_DIR_INVERTED`).
5. **HOME flag alignment** — the hub flag must trip the limit switch
   exactly at θ = 90°; then run 20 HOME→dep→drop→HOME cycles and
   confirm no `LOST_POS` (validates `INDEX_TOL_DEG` = 3° against real
   switch repeatability).
6. **Torque bench test (the §3 risk)** — load the disc with the real
   pockets/flaps + a worst-case item; run 135° indexes. Any stall →
   first raise Vref within the A4988's thermal limit, then reduce
   `PROFILE_ACCEL_RAD_S2`; if stalls persist, the drivetrain upgrade
   (disc-v1) is the answer — do not just slow the profile forever,
   cycle time is already 3–4× the design's.
7. **Servo angles** — `SERVO_A_REST_DEG` / `SERVO_A_TRIP_DEG` (arm must
   fully trip each pocket's latch and clear the rotating disc at rest),
   `SERVO_B_LOCK_DEG` / `SERVO_B_UNLOCK_DEG`, `SERVO_A_HOLD_MS`.
8. **Load cells (CAL serial mode, MAINT)** — per bin, in order:
   `CAL` → `TARE k` with the bin empty → place a known weight →
   `CALW k <grams>` → `CALSHOW` to verify. Factors + offsets persist
   in NVS. Re-tare with bins empty at every power-up check; re-run
   CALW if a cell or its mounting is disturbed. Also set
   `MIN_DEPOSIT_G` against the lightest real item (a plastic bottle
   is ~20–30 g; the 3 g default is a floor, not a target).
9. **VL53L0X threshold** — `VL53_PRESENT_MM` with real items
   (including a black bottle and a crumpled paper ball).
10. **KY-032 polarity + sensitivity** — each module's potentiometer
    set so a falling item reliably triggers and an empty throat never
    does; confirm `KY_ACTIVE_LOW` matches the modules' DO behaviour.
11. **Fill levels** — true bin depth into `BIN_DEPTH_MM`; HC-SR04
    readings vs a tape at 25/50/85 % fill.
12. **Boot-level check** — power up 5× with the door closed and the
    e-stop released (GPIO 12 LOW / GPIO 0 HIGH rules, §4) and once
    with the disc parked away from HOME; confirm clean boots.
13. **Network provisioning** — `WIFI_SSID/PASS`, `MQTT_HOST` = the
    laptop's LAN address, broker credentials (dev placeholders in
    config.h are not secrets to ship).

## 7. Open at build time

1. **AiPi-CAM firmware.** The camera board's own firmware (frame
   server for the laptop bridge) is not written in either variant —
   the bridge expects frames from the laptop side. Writing it is a
   separate, small task (ESP32-CAM web stream or capture-on-request).
2. **Disc inertia is docs/09's number** (r = 0.31 m, the old Ø620 —
   open decision D2). Ø640 raises I by roughly (0.32/0.31)² ≈ 7 %;
   the §3 margin absorbs that, but the bench test (§6.6) is the real
   verdict.
3. **Hatch state is commanded, not sensed** (§5). If a future parts
   order adds one microswitch, wire it as the hatch interlock and
   restore disc-v1's HATCH behaviour — the FSM state already waits in
   the right place (`HATCH_CONFIRM_MS`).
4. **docs/06 §5 vs docs/01 order, ≤ 1.2 s budget, COMM_PI name,
   timestamps** — inherited from disc-v1's open items
   (docs/disc-v1.md §7); the budget item is strictly worse here
   (§3) and the rest are unchanged.
