// =============================================================================
// SCWT Station — Rotary DISC (disc-v1) :: configuration
//
// EVERY hardware-specific value lives here. The state machine and controllers
// contain zero magic numbers. Recalibration = edit this file — never the logic.
//
// Tags (from 01_SCWT_AUTHORITATIVE_VALUES.md):
//   [DESIGN]  engineering decision in the SCWT design docs
//   [PRE]     preliminary / prototype value from the docs (docs/06 §7 tuning
//             knobs) — MUST be re-validated on the physical build; it is a
//             named constant here precisely so it can be changed in one place.
//   [ASSIGNMENT — verify at build]  GPIO/addr choice made by this firmware
//             because docs/03 does not assign one. Verify against the as-built
//             wiring before powering the station.
// =============================================================================
#pragma once
#include <Arduino.h>

// ---------------------------------------------------------------- identity --
static const char* STATION_CODE      = "ST-001";
static const char* STATION_MECHANISM = "disc";   // rotary disc, never chute/carriage

// ------------------------------------------------------------------- WiFi ---
// No Raspberry Pi: the ESP32 joins the same LAN as the laptop running the
// broker + backend + ai-service, exactly like firmware/rotary-v2.
static const char* WIFI_SSID         = "ecoloop-station";   // laptop hotspot / site AP
static const char* WIFI_PASS         = "change-me";         // provision at commissioning
static const char* MQTT_HOST         = "192.168.1.10";      // the LAPTOP's LAN address
static const uint16_t MQTT_PORT      = 1883;
static const char* MQTT_USER         = "station-";   // + STATION_CODE at runtime
static const char* MQTT_PASS         = "change-me";
static const char* MQTT_TOPIC_PREFIX = "ecoloop/stations";
static const char* NTP_SERVER        = "pool.ntp.org";      // [PRE] ts source for LOG events

// ------------------------------------------------------------- class map ----
// The laptop ai-service model classes are plastic / metal / paper / other
// (EcoLoop TrashNet model). The disc sectors are fixed by docs/02 §2.1:
//   sector 0 = Metal, 1 = Wood, 2 = Plastic, 3 = Paper   (never re-mapped)
//
// PROTOTYPE MAPPING — READ THIS: the model has NO wood class. Until a
// wood-capable model exists, the model's "other" class is routed to the
// Wood sector (k=1). This is a deliberate, visible prototype compromise,
// not a claim that "other" == wood.
static const uint8_t SECTOR_METAL   = 0;
static const uint8_t SECTOR_WOOD    = 1;   // receives model "other" (prototype)
static const uint8_t SECTOR_PLASTIC = 2;
static const uint8_t SECTOR_PAPER   = 3;
// Model class name -> sector, indexed by model class id of the ai-service
// (its class order is plastic, metal, paper, other — see ai-service/models).
// Prefer the class NAME on the wire; this table is the fallback for ids.
static const char* MODEL_CLASS_NAMES[4] = {"plastic", "metal", "paper", "other"};
static const uint8_t MODEL_ID_TO_SECTOR[4] = {
    SECTOR_PLASTIC,  // plastic -> k2
    SECTOR_METAL,    // metal   -> k0
    SECTOR_PAPER,    // paper   -> k3
    SECTOR_WOOD,     // other   -> k1 (Wood) — PROTOTYPE mapping, see above
};
static const char* SECTOR_CLASS_NAMES[4] = {"Metal", "Wood", "Plastic", "Paper"};

// ------------------------------------------------------------- pose table ---
// docs/06 §2 (canonical): theta_dep(k) = (45 - 90k) mod 360, drop at 0,
// HOME at 90 (Hall index). Sector k centre-line sits at theta + 90k.
static const float POSE_DEP_BASE_DEG = 45.0f;
static const float POSE_DEP_STEP_DEG = 90.0f;
static const float POSE_DROP_DEG     = 0.0f;
static const float POSE_HOME_DEG     = 90.0f;

// ------------------------------------------------------------- drivetrain ---
// NEMA 23 + TB6600 + 1:5 planetary (docs/02 §2.2, docs/06 §4).
static const float MOTOR_STEPS_REV   = 200.0f;   // 1.8° full steps [DESIGN]
static const int   MICROSTEPPING     = 8;        // [PRE] TB6600 DIP setting — confirm DIP at build; docs/06 §4 derives 8000 steps/rev at the disc from 200 x 8 x 5
static const float GEAR_RATIO        = 5.0f;     // 1:5 planetary [DESIGN, re-verify on prototype]
// = 8000 steps/rev at the disc (computed, never hardcode the product).
static const float STEPS_PER_REV_DISC = MOTOR_STEPS_REV * MICROSTEPPING * GEAR_RATIO;

// Motion profile — docs/06 §4 / docs/09 (symmetric trapezoid). [PRE]
// NOTE: with a=8 rad/s^2 and w=2.4 rad/s a 180° move takes ~1.61 s, which
// exceeds the docs' <=1.2 s budget — the profile values are kept as
// documented; the inconsistency is flagged in docs/disc-v1.md.
static const float PROFILE_ACCEL_RAD_S2  = 8.0f;    // [PRE] docs/06 §7 knob
static const float PROFILE_CRUISE_RAD_S  = 2.4f;    // [PRE] docs/06 §7 knob
static const uint32_t SETTLE_MS          = 200;     // [DESIGN] docs/06 §4 settle window
static const float ENCODER_VERIFY_TOL_DEG = 1.0f;   // [DESIGN] docs/06 §5: verify within 1° (disc frame)
static const float ENCODER_SANITY_DEG_PER_50MS = 6.0f;  // [DESIGN] docs/06 §6: |dTheta| < 6° per 50 ms loop
static const float HOMING_DEG_PER_SEC    = 45.0f;   // [PRE] low-speed CCW seek (docs/04 HOME mode)
static const uint32_t HOMING_TIMEOUT_MS  = 20000;   // [PRE] full rev at homing speed is 8 s; margin x2.5
static const uint32_t MOVE_TIMEOUT_MS    = 6000;    // [PRE] watchdog per move (docs/07 #9)

// Jam guard — docs/04 §3 / docs/07 #8: I_motor > 2.2 A sustained 500 ms.
static const float JAM_CURRENT_A         = 2.2f;    // [PRE] docs/06 §7 knob
static const uint32_t JAM_SUSTAIN_MS     = 500;     // [DESIGN]
static const float JAM_REVERSE_DEG       = 25.0f;   // [DESIGN] docs/07 #8 reverse 25°, retry once
static const float DRIVER_CURRENT_SET_A  = 2.8f;    // [PRE] TB6600 DIP current (docs/03) — documentation only
static const bool STEPPER_DIR_INVERTED   = false;   // [ASSIGNMENT — verify at build] set true if positive steps turn the disc CW on the as-built wiring (theta must increase CCW, docs/06 §1)

// ------------------------------------------------------------- deadlines ----
// docs/06 §5 sequence deadlines + docs/07 matrix.
static const uint32_t HATCH_CONFIRM_MS   = 1000;    // [DESIGN] docs/07 #4
static const uint32_t ITEM_PRESENT_MS    = 10000;   // [DESIGN] docs/07 #3
static const uint32_t CLASSIFY_MS        = 5000;    // [DESIGN] docs/07 #13 (laptop ack)
static const uint32_t FLAP_CONFIRM_MS    = 2000;    // [DESIGN] docs/07 #10
static const uint32_t DROP_CONFIRM_MS    = 3000;    // [DESIGN] docs/07 #11
static const uint32_t HOLD_TIMEOUT_MS    = 120000;  // [PRE] REJECT_HOLD auto-release to IDLE (item stays in plenum)
static const float CONFIDENCE_GATE       = 0.50f;   // [DESIGN] conf < 0.50 -> hold (docs/06, authoritative §3)

// ------------------------------------------------------------- actuators ----
static const uint32_t SOLENOID_PULSE_MS  = 500;     // [PRE] flap solenoid pulse width — set on prototype
static const float FLAP_RELEASE_TOL_DEG  = 2.0f;    // [DESIGN] docs/06 §6: flap only within 2° of 0°

// ------------------------------------------------------------ fill level ----
// 4 x JSN-SR04T, one per bin (docs/03). fill_pct = (depth - distance)/depth.
static const float BIN_DEPTH_MM          = 400.0f;  // [PRE] ~28 L crate depth — measure at build
static const float FILL_HIGH_PCT         = 85.0f;   // [DESIGN] docs/07 #15
static const float FILL_FULL_PCT         = 97.0f;   // [DESIGN] docs/07 #16
static const uint32_t US_ECHO_TIMEOUT_US = 30000;   // ~5 m max range

// ------------------------------------------------------------- GPIO map -----
// docs/03 assigns NO GPIOs. All pins below are
// [ASSIGNMENT — verify at build]. The pin budget is tight (4 solenoids +
// 4 ultrasonic trig/echo pairs + stepper), so: timing-critical signals are
// direct GPIO, slow switch sensing sits on two PCF8574 I2C expanders, and
// strapping pins (0,5,12,15) and USB-serial pins (1,3) are NOT used.
// Input-only pins (34-39) carry the ultrasonic echoes (no pull-up needed).
static const int PIN_STEP   = 25;   // TB6600 PUL
static const int PIN_DIR    = 26;   // TB6600 DIR
static const int PIN_ENABLE = 27;   // TB6600 ENA (LOW = enabled)
static const int PIN_I2C_SDA = 21;  // AS5600 + INA219 + 2x PCF8574 (+ opt. DS3231/OLED)
static const int PIN_I2C_SCL = 22;
static const int PIN_SOL_FLAP[4] = {13, 14, 18, 19};  // MOSFET gates, flap k=0..3
static const int PIN_SOL_HATCH   = 23;   // hatch lock solenoid (energized = open)
static const int PIN_US_TRIG[4]  = {32, 33, 16, 17};  // JSN-SR04T trigger k=0..3
static const int PIN_US_ECHO[4]  = {34, 35, 36, 39};  // JSN-SR04T echo k=0..3 (5V -> divider!)
static const int PIN_LED_ONBOARD = 2;    // DevKit built-in LED: link/heartbeat blink
// GPIO 4 is left unassigned (spare) in this pin map.

// ------------------------------------------------------- I2C devices --------
static const uint8_t I2C_ADDR_AS5600   = 0x36;  // fixed by design
static const uint8_t I2C_ADDR_INA219   = 0x40;  // [ASSIGNMENT — verify at build] A0/A1 jumpers
static const uint8_t I2C_ADDR_PCF_SW   = 0x20;  // [ASSIGNMENT — verify at build] switch expander
static const uint8_t I2C_ADDR_PCF_FLAP = 0x21;  // [ASSIGNMENT — verify at build] flap/LED expander
static const float INA219_SHUNT_OHMS  = 0.1f;  // [PRE] module shunt — confirm module variant at build
static const float INA219_MAX_A       = 3.2f;  // [PRE] calibration range for the current register

// PCF8574 #1 (switches) — all bits inputs (write 1s). Slow switch sensing
// belongs on I2C; homing precision is unaffected because final position is
// step/encoder referenced (see docs/disc-v1.md).
static const uint8_t PCF_BIT_HALL_HOME = 0;  // Hall HOME index, active LOW
static const uint8_t PCF_BIT_HATCH_SW  = 1;  // hatch interlock: bit LOW = hatch CLOSED
static const uint8_t PCF_BIT_DOOR_SW   = 2;  // service-door tamper: bit LOW = door CLOSED
static const uint8_t PCF_BIT_ESTOP     = 3;  // e-stop sense: bit LOW = PRESSED (hardware also cuts driver power)
static const uint8_t PCF_BIT_IR_INTAKE = 4;  // IR through-beam, deposit plenum, active LOW (blocked = LOW)
static const uint8_t PCF_BIT_IR_THROAT = 5;  // IR through-beam, bin throat, active LOW
// PCF8574 #2 (flaps + LED) — bits 0..3 flap-return microswitch inputs
// (bit LOW = flap CLOSED/returned), bits 4..6 RGB status LED outputs
// (write 0 = LED on, PCF sinks current), bit 7 spare.
static const uint8_t PCF_BIT_FLAP_RET0 = 0;  // flap return k on bit (PCF_BIT_FLAP_RET0 + k)
static const uint8_t PCF_BIT_LED_R = 4, PCF_BIT_LED_G = 5, PCF_BIT_LED_B = 6;

// ----------------------------------------------------------------- timing ---
static const uint32_t HEARTBEAT_MS       = 5000;
static const uint32_t TELEMETRY_MS       = 60000;   // docs/04: telemetry 60 s
static const uint8_t EVENT_QUEUE_LEN     = 8;       // CLOUD fault: ring buffer of pending terminal events
