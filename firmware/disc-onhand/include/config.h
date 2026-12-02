// =============================================================================
// SCWT Station — Rotary DISC, ON-HAND PARTS build (disc-onhand) :: config
//
// This variant runs the SCWT rotary disc (docs/06 choreography, docs/07
// faults) on the parts Mahmoud ALREADY OWNS from the carriage project —
// see docs/rotary-onhand.md for the full part-by-part mapping, the torque
// arithmetic behind the reduced motion profile, and the flagged risks.
// The design-faithful build (NEMA 23 + TB6600 + 1:5 planetary + AS5600 +
// solenoids, 24 V) is firmware/disc-v1 and is NOT changed by this variant.
//
// EVERY hardware-specific value lives here; logic contains no magic
// numbers. Tags: [DESIGN] from the SCWT docs, [PRE] preliminary/prototype
// value that MUST be re-validated on the physical build, [ASSIGNMENT —
// verify at build] GPIO/wiring choice made by this firmware.
// =============================================================================
#pragma once
#include <Arduino.h>

// ---------------------------------------------------------------- identity --
static const char* STATION_CODE      = "ST-001";
static const char* STATION_MECHANISM = "disc";   // rotary disc, never chute/carriage

// ------------------------------------------------------------------- WiFi ---
// No Raspberry Pi: the ESP32 joins the same LAN as the laptop running the
// broker + backend + ai-service, exactly like firmware/disc-v1 / rotary-v2.
static const char* WIFI_SSID         = "ecoloop-station";   // laptop hotspot / site AP
static const char* WIFI_PASS         = "change-me";         // provision at commissioning
static const char* MQTT_HOST         = "192.168.1.10";      // the LAPTOP's LAN address
static const uint16_t MQTT_PORT      = 1883;
static const char* MQTT_USER         = "station-";   // + STATION_CODE at runtime
static const char* MQTT_PASS         = "change-me";
static const char* MQTT_TOPIC_PREFIX = "ecoloop/stations";
static const char* NTP_SERVER        = "pool.ntp.org";      // [PRE] ts source for LOG events

// ------------------------------------------------------------- class map ----
// Identical to disc-v1 (docs/02 §2.1 sectors; prototype "other" -> Wood).
static const uint8_t SECTOR_METAL   = 0;
static const uint8_t SECTOR_WOOD    = 1;   // receives model "other" (prototype)
static const uint8_t SECTOR_PLASTIC = 2;
static const uint8_t SECTOR_PAPER   = 3;
static const char* MODEL_CLASS_NAMES[4] = {"plastic", "metal", "paper", "other"};
static const uint8_t MODEL_ID_TO_SECTOR[4] = {
    SECTOR_PLASTIC,  // plastic -> k2
    SECTOR_METAL,    // metal   -> k0
    SECTOR_PAPER,    // paper   -> k3
    SECTOR_WOOD,     // other   -> k1 (Wood) — PROTOTYPE mapping
};
static const char* SECTOR_CLASS_NAMES[4] = {"Metal", "Wood", "Plastic", "Paper"};

// ------------------------------------------------------------- pose table ---
// docs/06 §2 (canonical, IDENTICAL to disc-v1): theta_dep(k) = (45 - 90k)
// mod 360, drop at 0, HOME at 90 (limit-switch index in this variant).
static const float POSE_DEP_BASE_DEG = 45.0f;
static const float POSE_DEP_STEP_DEG = 90.0f;
static const float POSE_DROP_DEG     = 0.0f;
static const float POSE_HOME_DEG     = 90.0f;

// ------------------------------------------------------------- drivetrain ---
// SUBSTITUTION (flagged risk #1, docs/rotary-onhand.md §3): NEMA 17 +
// A4988, DIRECT DRIVE — there is no gearbox in the on-hand parts, so
// steps/rev = 200 x microstepping (NO x5 planetary term).
static const float MOTOR_STEPS_REV   = 200.0f;   // 1.8° full steps, NEMA 17
static const int   MICROSTEPPING     = 16;       // [ASSIGNMENT] wire A4988 MS1/MS2/MS3 HIGH for 1/16; if the DIP/jumpers differ, this constant MUST match or every angle is wrong
static const float GEAR_RATIO        = 1.0f;     // direct drive — no planetary
// = 3200 steps/rev at the disc (computed, never hardcode the product).
static const float STEPS_PER_REV_DISC = MOTOR_STEPS_REV * MICROSTEPPING * GEAR_RATIO;

// Motion profile — REDUCED for NEMA 17 torque (docs/rotary-onhand.md §3
// shows the arithmetic: I_disc ~= 0.23 kg m^2 (docs/09 [PRE]); at
// alpha = 0.8 rad/s^2 the inertia torque is 0.184 N m; + 0.10 N m friction
// allowance = ~0.284 N m required, inside a 0.4-0.6 N m NEMA 17 with
// ~29% margin at the weakest rating. The design profile (8 rad/s^2)
// would need ~1.94 N m — impossible for this motor.)
// Worst-case index times at this profile (trapezoid math in the doc):
//   45 deg: 1.98 s | 90 deg: 2.80 s | 135 deg: 3.46 s | 180 deg: 4.11 s
// The docs' <= 1.2 s indexing budget is NOT met by this variant.
static const float PROFILE_ACCEL_RAD_S2  = 0.8f;    // [PRE] torque-sized, see doc §3
static const float PROFILE_CRUISE_RAD_S  = 1.2f;    // [PRE] torque-sized, see doc §3
static const uint32_t SETTLE_MS          = 200;     // [DESIGN] docs/06 §4 settle window
static const float HOMING_DEG_PER_SEC    = 45.0f;   // [PRE] low-speed seek of the limit-switch index
static const uint32_t HOMING_TIMEOUT_MS  = 20000;   // [PRE] full rev at homing speed is 8 s; margin x2.5
static const uint32_t MOVE_TIMEOUT_MS    = 9000;    // [PRE] absolute cap; worst legit move is ~4.1 s + settle
// Step-time watchdog (replaces disc-v1's INA219 jam sensing — there is no
// current sensor in this build): a move must finish within
// expected_trapezoid_time x WATCHDOG_MARGIN + WATCHDOG_SLACK_MS. This
// catches controller/driver hangs; a pure mechanical stall is caught by
// the HOME-index cross-checks in the controller (see disc_controller.h).
static const float WATCHDOG_MARGIN       = 1.6f;    // [PRE]
static const uint32_t WATCHDOG_SLACK_MS  = 1500;    // [PRE]
// HOME-index verification: moves that end at, or cross, theta = 90 must
// agree with the limit switch within this many degrees, else LOST_POS /
// JAM (probable slip/stall). [PRE]
static const float INDEX_TOL_DEG         = 3.0f;
static const float JAM_REVERSE_DEG       = 25.0f;   // [DESIGN] docs/07 #8 reverse 25°, retry once
static const bool STEPPER_DIR_INVERTED   = false;   // [ASSIGNMENT — verify at build] positive steps must turn the disc CCW (theta +, docs/06 §1)
// A4988 current: set Vref for the motor's rated phase current (typical
// NEMA 17: 1.2-1.7 A). A4988 without active cooling sustains ~1 A/phase;
// the BOM heatsink is fitted. Documentation only — Vref is a screwdriver
// setting, not firmware. [PRE]
static const float DRIVER_CURRENT_SET_A  = 1.2f;

// ------------------------------------------------------------- deadlines ----
// docs/06 §5 sequence deadlines + docs/07 matrix — identical to disc-v1.
static const uint32_t HATCH_CONFIRM_MS   = 1000;    // [DESIGN] docs/07 #4 — in this variant: hatch-lock servo travel allowance (no interlock switch exists; see docs/rotary-onhand.md §5)
static const uint32_t ITEM_PRESENT_MS    = 10000;   // [DESIGN] docs/07 #3
static const uint32_t CLASSIFY_MS        = 5000;    // [DESIGN] docs/07 #13 (laptop ack)
static const uint32_t FLAP_CONFIRM_MS    = 2000;    // [DESIGN] docs/07 #10 — here: KY-032 drop evidence window
static const uint32_t DROP_CONFIRM_MS    = 3000;    // [DESIGN] docs/07 #11
static const uint32_t HOLD_TIMEOUT_MS    = 120000;  // [PRE] REJECT_HOLD auto-release to IDLE
static const float CONFIDENCE_GATE       = 0.50f;   // [DESIGN] conf < 0.50 -> hold

// ------------------------------------------------------------- actuators ----
// MG996R servos replace ALL solenoids of the design (docs/rotary-onhand.md
// §2): servo A = stationary flap-release arm at the theta=0 drop position
// (trips whichever pocket flap is aligned there); servo B = intake hatch
// lock. Powered from the 5 V / 5 A buck rail, NOT from the ESP32 5 V pin.
static const float SERVO_A_REST_DEG      = 10.0f;   // [PRE] arm parked clear of the disc
static const float SERVO_A_TRIP_DEG      = 80.0f;   // [PRE] arm swung into the flap latch — set on prototype
static const uint32_t SERVO_A_HOLD_MS    = 600;     // [PRE] time held at trip angle
static const float SERVO_B_LOCK_DEG      = 0.0f;    // [PRE] hatch locked
static const float SERVO_B_UNLOCK_DEG    = 90.0f;   // [PRE] hatch unlocked
static const uint32_t SERVO_TRAVEL_MS    = 700;     // [PRE] MG996R ~0.17 s/60 deg at 5 V; margin for load
static const float FLAP_RELEASE_TOL_DEG  = 2.0f;    // [DESIGN] docs/06 §6: release only within 2° of 0°

// ------------------------------------------------------------ fill level ----
// 4 x HC-SR04, one per bin (replaces the design's JSN-SR04T — the HC-SR04
// is NOT waterproof; bins must stay dry, see doc §2). fill = (depth -
// distance)/depth, identical formula to disc-v1.
static const float BIN_DEPTH_MM          = 400.0f;  // [PRE] ~28 L crate depth — measure at build
static const float FILL_HIGH_PCT         = 85.0f;   // [DESIGN] docs/07 #15
static const float FILL_FULL_PCT         = 97.0f;   // [DESIGN] docs/07 #16
static const uint32_t US_ECHO_WINDOW_MS  = 60;      // shared-trig ping: echoes land within ~25 ms (4 m max)

// ---------------------------------------------------------- intake sense --
// VL53L0X ToF at the intake replaces the design's IR through-beam.
// Item present = measured distance below this threshold. [PRE]
static const uint16_t VL53_PRESENT_MM    = 250;     // funnel throat depth — measure at build
static const uint32_t VL53_TIMEOUT_MS    = 500;     // pololu lib read timeout

// --------------------------------------------------------- drop confirm ---
// KY-032 at each bin throat replaces the design's throat IR pair.
// KY-032 DO idles HIGH and pulls LOW on detection (LM393, module
// dependent) — if the as-built modules behave inversely, flip this.
static const bool KY_ACTIVE_LOW          = true;    // [ASSIGNMENT — verify at build]

// ------------------------------------------------------------ load cells --
// RESTORED in this variant (the disc design dropped them): one 10 kg
// load cell + HX711 under each STATIONARY bin = per-bin deposit weight
// verification. All 4 HX711 share ONE SCK line (PIN_HX711_SCK): they are
// clocked in lockstep at the same gain (128), and each module's DT is
// read individually — see docs/rotary-onhand.md §4. Calibration factors
// and tare offsets are set in the CAL serial mode and persisted in NVS.
static const float HX711_DEFAULT_FACTOR  = 1.0f;    // placeholder until CAL — weights are meaningless before calibration
static const float MIN_DEPOSIT_G         = 3.0f;    // [PRE] weight delta at/above this = verified deposit
static const uint32_t WEIGHT_SETTLE_MS   = 800;     // [PRE] let the bin settle after the drop before weighing

// ------------------------------------------------------------- GPIO map -----
// docs/03 assigns NO GPIOs; all pins are [ASSIGNMENT — verify at build].
// Direct GPIO only (no PCF8574 in the on-hand parts). The pin budget is
// the tightest constraint of this variant — see docs/rotary-onhand.md §4
// for the sharing tricks (HX711 shared SCK, HC-SR04 shared TRIG with
// interrupt echo capture) and the strapping-pin wiring rules for
// GPIO 0 / 12 / 15. USB-serial pins (1, 3) are NOT used (serial = the
// MAINT/CAL console). Input-only pins 34-39 carry the HX711 DT lines.
static const int PIN_STEP   = 25;   // A4988 STEP
static const int PIN_DIR    = 26;   // A4988 DIR
static const int PIN_ENABLE = 27;   // A4988 EN (LOW = enabled)
static const int PIN_I2C_SDA = 21;  // VL53L0X (only I2C device in this build)
static const int PIN_I2C_SCL = 22;
static const int PIN_SERVO_A = 13;  // flap-release arm at the drop position
static const int PIN_SERVO_B = 14;  // intake hatch lock
static const int PIN_US_TRIG = 32;  // HC-SR04 trigger, SHARED by all 4 sensors
static const int PIN_US_ECHO[4] = {33, 16, 17, 18};  // HC-SR04 echo k=0..3 (5 V logic -> divider per line!)
static const int PIN_HX711_SCK = 19;                 // HX711 clock, SHARED by all 4 modules
static const int PIN_HX711_DT[4] = {34, 35, 36, 39}; // HX711 data k=0..3 (input-only pins)
static const int PIN_KY032[4] = {23, 4, 2, 5};       // KY-032 drop confirm k=0..3 (GPIO 2 = former onboard-LED pin; the LED is not used in this build)
static const int PIN_HOME_SW  = 15;  // limit switch, disc-hub flag at theta=90. INPUT_PULLUP, contact to GND: LOW = index present. (GPIO 15: either boot level is safe.)
static const int PIN_DOOR_SW  = 12;  // service-door switch. Contact to GND when door CLOSED: LOW = closed. (GPIO 12 MUST idle LOW at boot — a closed door gives exactly that; do not power up with the door open, see doc §4.)
static const int PIN_ESTOP    = 0;   // e-stop AUX contact sense. INPUT_PULLUP, contact to GND when PRESSED: LOW = pressed, idle HIGH. (GPIO 0 must idle HIGH at boot — the un-pressed e-stop gives exactly that. The e-stop ALSO cuts A4988 + servo power in hardware; this sense line is advisory.)

// ----------------------------------------------------------------- timing ---
static const uint32_t HEARTBEAT_MS       = 5000;
static const uint32_t TELEMETRY_MS       = 60000;   // docs/04: telemetry 60 s
static const uint8_t EVENT_QUEUE_LEN     = 8;       // CLOUD fault: ring buffer of pending terminal events
