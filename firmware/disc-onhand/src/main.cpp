// =============================================================================
// SCWT Station — Rotary DISC, ON-HAND PARTS build (disc-onhand) :: entrypoint
//
// Layers:  MQTT layer -> Disc FSM (here) -> DiscController -> A4988
//          Sensors (VL53L0X / HC-SR04 / KY-032 / HX711 / switches) feed both.
//          MG996R servos: A = flap-release arm at the drop pose,
//          B = intake hatch lock.
//
// Same choreography, deadlines and fault codes as firmware/disc-v1
// (docs/06 §5 states in docs/01 order; docs/07 matrix) — the differences
// are the on-hand substitutions, each flagged in docs/rotary-onhand.md:
// solenoids -> servos, IR beam -> VL53L0X, throat IR -> KY-032 x4,
// JSN-SR04T -> HC-SR04 x4, Hall -> limit switch, encoder/INA219 checks ->
// step-time watchdog + HOME-index cross-checks, and load cells RESTORED
// under the stationary bins as deposit weight verification (with a real
// CAL serial mode, persisted in NVS).
//
// Architecture (Mahmoud, 2026-12-02): NO Raspberry Pi. The ESP32 joins
// the laptop's LAN and talks MQTT directly (broker + backend + ai-service
// run on the laptop). Recovery rule (docs/06 §6): after any FAULT, motion
// resumes only via HOME.
// =============================================================================
#include <Arduino.h>
#include <ESP32Servo.h>
#include <esp_system.h>

#include "config.h"
#include "disc_controller.h"
#include "disc_fsm.h"
#include "mqtt_station.h"
#include "pose_map.h"
#include "sensors.h"

// ----------------------------------------------------------------- objects --
static PoseMap poseMap(STEPS_PER_REV_DISC, POSE_DEP_BASE_DEG, POSE_DEP_STEP_DEG,
                       POSE_DROP_DEG, POSE_HOME_DEG);
static Sensors sensors;
static DiscController disc(PIN_STEP, PIN_DIR, PIN_ENABLE, poseMap, sensors);
static MqttStationLayer mqttLayer(STATION_CODE, MQTT_TOPIC_PREFIX);
static Servo servoRelease;  // servo A: flap-release arm at theta = 0
static Servo servoHatch;    // servo B: intake hatch lock

// ------------------------------------------------------------------- state --
static DiscState state = DiscState::BOOT;
static char activeOp[40] = {0};
static char activeUser[40] = {0};
static char modelClass[16] = {0};   // ai-service class name, e.g. "plastic"
static float activeConf = 0.0f;
static uint8_t activeSector = 0;
static uint32_t stateMs = 0;        // when the current state was entered
static bool noDepositRetried = false;
static bool jamRetried = false;
static bool lostPosRetried = false;
static bool classifyArrived = false;
static bool classifyHold = false;
static bool classifyEmpty = false;
static float classifyConf = 0.0f;
static char classifyClass[16] = {0};
static bool releaseTripped = false;   // servo A currently at trip angle
static uint32_t releaseReturnMs = 0;  // when servo A must swing back
static bool flapWarned = false;
static bool dropConfirmed = false;
// Load-cell verification for the active cycle (target bin).
static bool baselineOk = false;
static float baselineWeightG = 0.0f;
static bool weightDone = false;
static float depositWeightG = -1.0f;  // <0 = no scale reading
static bool weightVerified = false;
static bool mainsFaultPending = false;
static bool recoveringHome = false;  // homing as fault recovery -> then IDLE
static DiscState resumeAfterHome = DiscState::IDLE;
static float fillCache[4] = {-1, -1, -1, -1};
static uint32_t lastHeartbeat = 0, lastTelemetry = 0;
static bool calMode = false;  // CAL serial mode (MAINT only)

// ------------------------------------------------------------ forward decls --
void setState(DiscState s);
void enterFault(const char* code, const char* severity);
void startHomingRecovery(DiscState after);
void refreshFillCache();
void driveCycle();
void driveMotionState(DiscState arrivedState);
void handleSerial();

// -------------------------------------------------------------------- setup --
void setup() {
  Serial.begin(115200);
  sensors.begin();
  disc.begin();
  // Servos to their safe poses before anything moves: release arm parked,
  // hatch locked. (ESP32Servo allocates LEDC channels; MG996R pulse range
  // 500-2400 us.)
  servoRelease.attach(PIN_SERVO_A, 500, 2400);
  servoRelease.write(static_cast<int>(SERVO_A_REST_DEG));
  servoHatch.attach(PIN_SERVO_B, 500, 2400);
  servoHatch.write(static_cast<int>(SERVO_B_LOCK_DEG));
  setState(DiscState::HOMING);

  // MAINS (docs/07 #12): a brown-out reset means the last cycle died with
  // the power. Report it once the broker is reachable.
  if (esp_reset_reason() == ESP_RST_BROWNOUT) mainsFaultPending = true;

  // Boot homing may block (rotary-v2 pattern): no commands are accepted
  // until the disc is indexed at HOME.
  if (!disc.startHoming()) enterFault(fault::TIMEOUT, "critical");
  while (disc.isMoving()) disc.tick();
  if (!disc.isHomed()) {
    enterFault(fault::LOST_POS, "critical");
  } else {
    setState(DiscState::IDLE);
  }

  configTime(0, 0, NTP_SERVER);  // best-effort; LOG ts falls back to uptime
  mqttLayer.begin();

  mqttLayer.onSession = [](const char* op, const char* user) {
    if (state != DiscState::IDLE || !disc.isHomed() || calMode) return;
    strncpy(activeOp, op, sizeof(activeOp) - 1);
    strncpy(activeUser, user, sizeof(activeUser) - 1);
    noDepositRetried = jamRetried = lostPosRetried = false;
    baselineOk = false;
    weightDone = false;
    depositWeightG = -1.0f;
    weightVerified = false;
    setState(DiscState::OPEN_HATCH);
  };
  mqttLayer.onClassifyResult = [](const char* op, const JsonDocument& doc) {
    if (state != DiscState::CAPTURE) return;
    if (strncmp(op, activeOp, sizeof(activeOp)) != 0) return;
    classifyArrived = true;
    classifyHold = (strcmp(doc["gate"] | "", "hold") == 0);
    classifyEmpty = doc["class"].isNull() && doc["class_id"].isNull();
    classifyConf = doc["conf"] | 0.0f;
    const char* cls = doc["class"] | "";
    strncpy(classifyClass, cls, sizeof(classifyClass) - 1);
    // SCWT-order class_id (0=Metal,1=Wood,2=Plastic,3=Paper) also accepted
    // (same handling as disc-v1).
    if (classifyClass[0] == 0 && !classifyEmpty) {
      int cid = doc["class_id"] | -1;
      if (cid >= 0 && cid < 4) {
        strncpy(classifyClass, SECTOR_CLASS_NAMES[cid],
                sizeof(classifyClass) - 1);
        classifyClass[0] = tolower(classifyClass[0]);
        classifyEmpty = false;
      }
    }
  };
  mqttLayer.onClearHold = [](const char* op) {
    if (state == DiscState::REJECT_HOLD || state == DiscState::FAULT) {
      startHomingRecovery(DiscState::IDLE);
    }
  };
  mqttLayer.onAbort = [](const char* op) {
    if (state != DiscState::IDLE && state != DiscState::HOMING) {
      disc.emergencyStop();
      enterFault(fault::TIMEOUT, "critical");  // aborted by operator command
    }
  };

  if (mainsFaultPending && mqttLayer.connected()) {
    mqttLayer.publishFault("", fault::MAINS, "critical",
                           "brown-out reset detected at boot");
    mainsFaultPending = false;
  }
}

// --------------------------------------------------------------------- loop --
void loop() {
  mqttLayer.loop();
  disc.tick();

  // E-stop sense: hardware cuts A4988 + servo power directly; firmware
  // mirrors it into a stopped, faulted state (docs/03 e-stop; the docs/07
  // matrix assigns it no code — ESTOP is the flagged addition, as disc-v1).
  if (sensors.estopPressed() && state != DiscState::FAULT &&
      state != DiscState::BOOT) {
    disc.emergencyStop();
    enterFault(fault::ESTOP, "critical");
  }
  // Door opened mid-sort (docs/07 #5): park immediately.
  if (!sensors.doorClosed() && state != DiscState::IDLE &&
      state != DiscState::MAINT && state != DiscState::FAULT &&
      state != DiscState::HOMING && state != DiscState::BOOT &&
      state != DiscState::REJECT_HOLD) {
    disc.emergencyStop();
    enterFault(fault::DOOR, "critical");
  }
  // Broker loss while moving -> safe state (rotary-v2 §20 pattern).
  if (!mqttLayer.connected() && disc.isMoving()) {
    disc.emergencyStop();
    enterFault(fault::CLOUD, "info");
  }

  driveCycle();
  handleSerial();

  // NOTE: no status LED in this variant — GPIO 2 (the DevKit LED pin) is
  // KY-032 k=2 here. Status is via MQTT state events + the serial console.

  if (millis() - lastHeartbeat > HEARTBEAT_MS) {
    lastHeartbeat = millis();
    mqttLayer.publishHeartbeat(discStateName(state), disc.thetaDeg());
  }
  if (millis() - lastTelemetry > TELEMETRY_MS) {
    lastTelemetry = millis();
    refreshFillCache();
    mqttLayer.publishTelemetry(disc.thetaDeg(), discStateName(state), fillCache);
  }
}

// ------------------------------------------------------------- state engine --
void setState(DiscState s) {
  state = s;
  stateMs = millis();
  mqttLayer.publishState(activeOp, discStateName(s), [](JsonObject& o) {
    o["theta_deg"] = disc.thetaDeg();
  });
  Serial.printf("[FSM] %s (theta=%.1f)\n", discStateName(s), disc.thetaDeg());
}

void enterFault(const char* code, const char* severity) {
  mqttLayer.publishFault(activeOp, code, severity);
  setState(DiscState::FAULT);
}

void startHomingRecovery(DiscState after) {
  resumeAfterHome = after;
  recoveringHome = true;
  disc.clearEstop();
  disc.clearFault();
  setState(DiscState::HOMING);
  if (!disc.startHoming()) {
    recoveringHome = false;
    enterFault(fault::TIMEOUT, "critical");
  }
}

void refreshFillCache() {
  sensors.pingFillSensors();
  for (uint8_t k = 0; k < 4; ++k) fillCache[k] = sensors.readFillPct(k);
}

// Sector for a model class NAME (config.h prototype mapping table).
static int sectorForModelClass(const char* name) {
  for (uint8_t i = 0; i < 4; ++i)
    if (strcmp(name, MODEL_CLASS_NAMES[i]) == 0) return MODEL_ID_TO_SECTOR[i];
  // SCWT class names arriving capitalised ("Metal") map to their own sector.
  for (uint8_t k = 0; k < 4; ++k)
    if (strcasecmp(name, SECTOR_CLASS_NAMES[k]) == 0) return k;
  return -1;
}

// Enter a motion state AND start its move (used on recovery resume, where
// driveMotionState's arrival chaining does not apply).
static void enterMotionState(DiscState s) {
  float target = poseMap.thetaHome();
  if (s == DiscState::GOTO_DEP) target = poseMap.thetaDep(activeSector);
  if (s == DiscState::GOTO_DROP) target = poseMap.thetaDrop();
  if (disc.moveTo(target))
    setState(s);
  else
    enterFault(fault::TIMEOUT, "critical");
}

void driveCycle() {
  uint32_t now = millis();
  switch (state) {
    case DiscState::HOMING: {
      if (disc.fault() == MotionFault::TIMEOUT) {
        enterFault(fault::TIMEOUT, "critical");
        return;
      }
      if (!disc.isMoving()) {
        if (disc.isHomed()) {
          recoveringHome = false;
          DiscState after = resumeAfterHome;
          resumeAfterHome = DiscState::IDLE;
          if (after == DiscState::GOTO_DEP || after == DiscState::GOTO_DROP ||
              after == DiscState::SETTLE)
            enterMotionState(after);
          else
            setState(after);
        } else if (disc.status() == DiscStatus::IDLE ||
                   disc.status() == DiscStatus::UNHOMED) {
          disc.startHoming();
        }
      }
      return;
    }
    case DiscState::IDLE: {
      // Service door open while idle -> MAINT (docs/04): serial jog + CAL.
      if (!sensors.doorClosed()) setState(DiscState::MAINT);
      return;
    }
    case DiscState::MAINT: {
      if (sensors.doorClosed()) {
        calMode = false;
        startHomingRecovery(DiscState::IDLE);
      }
      return;
    }
    case DiscState::OPEN_HATCH: {
      // Servo B unlocks the hatch. There is NO interlock switch in this
      // build: HATCH_CONFIRM_MS is only the servo travel allowance, and
      // "the user opened the hatch" is proven by the VL53L0X seeing the
      // item in ITEM_PRESENT (docs/rotary-onhand.md §5 — the HATCH fault
      // cannot fire from feedback in this variant).
      servoHatch.write(static_cast<int>(SERVO_B_UNLOCK_DEG));
      if (now - stateMs >= SERVO_TRAVEL_MS) setState(DiscState::ITEM_PRESENT);
      return;
    }
    case DiscState::ITEM_PRESENT: {
      if (sensors.itemPresent()) {
        setState(DiscState::CLOSE_HATCH);
        return;
      }
      if (now - stateMs > ITEM_PRESENT_MS) {
        servoHatch.write(static_cast<int>(SERVO_B_LOCK_DEG));
        mqttLayer.publishFault(activeOp, fault::NO_DEPOSIT, "warn");
        if (!noDepositRetried) {  // docs/07 #3: retry once, then alert/IDLE
          noDepositRetried = true;
          setState(DiscState::OPEN_HATCH);
        } else {
          setState(DiscState::IDLE);
        }
      }
      return;
    }
    case DiscState::CLOSE_HATCH: {
      servoHatch.write(static_cast<int>(SERVO_B_LOCK_DEG));
      if (now - stateMs >= SERVO_TRAVEL_MS) {
        classifyArrived = classifyHold = classifyEmpty = false;
        classifyClass[0] = 0;
        mqttLayer.publishClassifyRequest(activeOp);
        setState(DiscState::CAPTURE);
      }
      return;
    }
    case DiscState::CAPTURE: {
      if (classifyArrived) {
        activeConf = classifyConf;
        strncpy(modelClass, classifyClass, sizeof(modelClass) - 1);
        setState(DiscState::CONFIRM);
        return;
      }
      if (now - stateMs > CLASSIFY_MS) {
        // docs/07 #13: laptop did not ack — HOLD the item, attendant path.
        mqttLayer.publishFault(activeOp, fault::COMM_PI, "warn",
                               "classify_result timeout (MQTT)");
        setState(DiscState::REJECT_HOLD);
      }
      return;
    }
    case DiscState::CONFIRM: {
      if (classifyEmpty) {
        mqttLayer.publishFault(activeOp, fault::NO_OBJ, "warn");
        setState(DiscState::REJECT_HOLD);
        return;
      }
      if (classifyHold || activeConf < CONFIDENCE_GATE) {
        mqttLayer.publishFault(activeOp, fault::LOW_CONF, "warn");
        setState(DiscState::REJECT_HOLD);
        return;
      }
      int k = sectorForModelClass(modelClass);
      if (k < 0) {  // unknown class string: cannot sort safely -> hold
        mqttLayer.publishFault(activeOp, fault::NO_OBJ, "warn",
                               "unknown class from ai-service");
        setState(DiscState::REJECT_HOLD);
        return;
      }
      activeSector = static_cast<uint8_t>(k);
      // Fill gate for the target bin (docs/07 #15/#16).
      sensors.pingFillSensors();
      float fill = sensors.readFillPct(activeSector);
      if (fill >= 0) fillCache[activeSector] = fill;
      if (fill >= FILL_FULL_PCT) {
        mqttLayer.publishFault(activeOp, fault::FILL_FULL, "critical");
        setState(DiscState::REJECT_HOLD);
        return;
      }
      if (fill >= FILL_HIGH_PCT) {
        mqttLayer.publishFault(activeOp, fault::FILL_HIGH, "warn");
        setState(DiscState::REJECT_HOLD);
        return;
      }
      // Load-cell baseline for the target bin (disc stationary here).
      // If the scale is not ready, verification is skipped for this
      // cycle and the LOG event says so (weight_g absent).
      baselineOk = sensors.binWeightG(activeSector, baselineWeightG);
      jamRetried = lostPosRetried = false;
      if (disc.moveTo(poseMap.thetaDep(activeSector)))
        setState(DiscState::GOTO_DEP);
      else
        enterFault(fault::TIMEOUT, "critical");
      return;
    }
    case DiscState::GOTO_DEP:
      driveMotionState(DiscState::GOTO_DROP);
      return;
    case DiscState::GOTO_DROP:
      driveMotionState(DiscState::RELEASE);
      return;
    case DiscState::RELEASE: {
      // docs/06 §6 safeguard: release ONLY within 2 deg of 0 and stationary.
      if (disc.isMoving() ||
          fabsf(poseMap.shortestDelta(disc.thetaDeg(), POSE_DROP_DEG)) >
              FLAP_RELEASE_TOL_DEG) {
        enterFault(fault::LOST_POS, "critical");
        return;
      }
      // Servo A (stationary, at the drop position) trips the aligned
      // pocket's flap latch — replaces the design's per-bin solenoids.
      servoRelease.write(static_cast<int>(SERVO_A_TRIP_DEG));
      releaseTripped = true;
      releaseReturnMs = now + SERVO_A_HOLD_MS;
      flapWarned = false;
      dropConfirmed = false;
      setState(DiscState::DROP_CONFIRM);
      return;
    }
    case DiscState::DROP_CONFIRM: {
      if (releaseTripped && now >= releaseReturnMs) {
        servoRelease.write(static_cast<int>(SERVO_A_REST_DEG));
        releaseTripped = false;
      }
      // Drop evidence: the target bin's KY-032 throat sensor.
      if (sensors.dropDetected(activeSector)) {
        dropConfirmed = true;
        setState(DiscState::SETTLE);
        if (disc.moveTo(poseMap.thetaHome())) return;
        enterFault(fault::TIMEOUT, "critical");
        return;
      }
      if (now - stateMs > FLAP_CONFIRM_MS && !flapWarned &&
          !releaseTripped) {
        // docs/07 #10: release cycle completed, no drop evidence in 2 s.
        flapWarned = true;
        mqttLayer.publishFault(activeOp, fault::FLAP, "warn",
                               "no KY-032 drop evidence after release");
      }
      if (now - stateMs > DROP_CONFIRM_MS) {
        // docs/07 #11: may-be-in-bin — log it flagged, attendant verifies.
        mqttLayer.publishFault(activeOp, fault::DROPNOCONF, "info");
        dropConfirmed = false;
        setState(DiscState::SETTLE);
        if (disc.moveTo(poseMap.thetaHome())) return;
        enterFault(fault::TIMEOUT, "critical");
      }
      return;
    }
    case DiscState::SETTLE:
      driveMotionState(DiscState::LOG);
      return;
    case DiscState::LOG: {
      // Load-cell verification: let the bin settle, then weigh again.
      if (!weightDone) {
        if (now - stateMs < WEIGHT_SETTLE_MS) return;
        weightDone = true;
        float after = 0.0f;
        if (baselineOk && sensors.binWeightG(activeSector, after)) {
          depositWeightG = after - baselineWeightG;
          weightVerified = depositWeightG >= MIN_DEPOSIT_G;
          if (dropConfirmed && !weightVerified) {
            // KY-032 saw a drop but the bin gained ~nothing: flag it
            // (docs/07 #11 semantics) — the event carries the truth.
            mqttLayer.publishFault(activeOp, fault::DROPNOCONF, "info",
                                   "drop seen but no weight delta in bin");
          }
        }
      }
      refreshFillCache();
      mqttLayer.publishDepositResult(activeOp, activeUser, modelClass,
                                     activeConf, activeSector, dropConfirmed,
                                     fillCache, depositWeightG,
                                     weightVerified);
      mqttLayer.publishState(activeOp, "LOG");
      activeOp[0] = 0;
      setState(DiscState::IDLE);
      return;
    }
    case DiscState::REJECT_HOLD: {
      // Item stays in the plenum; hatch remains locked. Attendant clears
      // via clear_hold, or the hold times out back to IDLE.
      if (now - stateMs > HOLD_TIMEOUT_MS) setState(DiscState::IDLE);
      return;
    }
    case DiscState::FAULT: {
      // Recovery only via HOME (docs/06 §6): clear_hold / serial CLEAR.
      if (!sensors.doorClosed()) setState(DiscState::MAINT);
      return;
    }
    default:
      return;
  }
}

// Shared motion-state driver for GOTO_DEP / GOTO_DROP / SETTLE, including
// the docs/07 recovery paths for the motion faults.
void driveMotionState(DiscState arrivedState) {
  MotionFault f = disc.fault();
  if (f != MotionFault::NONE) {
    if (f == MotionFault::JAM && !jamRetried) {
      // docs/07 #8: reverse 25 deg, re-attempt once. Re-HOME first so the
      // retry's absolute target is trustworthy, then re-run this state.
      jamRetried = true;
      mqttLayer.publishFault(activeOp, fault::JAM, "critical",
                             "jam/index mismatch: reverse + re-home + retry");
      disc.clearEstop();
      disc.jogDeg(-disc.lastMoveSign() * JAM_REVERSE_DEG);
      resumeAfterHome = state;  // re-enter the same motion state after HOME
      recoveringHome = true;
      setState(DiscState::HOMING);
      return;
    }
    if (f == MotionFault::LOST_POS && !lostPosRetried) {
      // docs/07 #7: re-HOME via the index switch, re-seek; resume once.
      lostPosRetried = true;
      mqttLayer.publishFault(activeOp, fault::LOST_POS, "critical",
                             "re-home and re-seek once");
      resumeAfterHome = state;
      recoveringHome = true;
      disc.clearEstop();
      setState(DiscState::HOMING);
      disc.startHoming();
      return;
    }
    const char* code = fault::TIMEOUT;
    if (f == MotionFault::LOST_POS) code = fault::LOST_POS;
    if (f == MotionFault::JAM) code = fault::JAM;
    enterFault(code, "critical");
    return;
  }
  if (disc.isMoving()) return;
  if (disc.status() != DiscStatus::IDLE) return;  // e.g. ESTOP via safety path
  // Arrived and verified.
  if (arrivedState == DiscState::GOTO_DROP) {
    if (disc.moveTo(poseMap.thetaDrop())) {
      setState(DiscState::GOTO_DROP);
    } else {
      enterFault(fault::TIMEOUT, "critical");
    }
  } else if (arrivedState == DiscState::RELEASE) {
    setState(DiscState::RELEASE);
  } else if (arrivedState == DiscState::LOG) {
    setState(DiscState::LOG);
  }
}

// ------------------------------------------------------------ serial MAINT --
// Field-service serial commands (docs/04 MAINT): STATUS, JOG <deg>, HOME,
// CLEAR, FILL, WEIGHT — plus the CAL mode for the HX711 load cells
// (this variant HAS load cells, so CAL is fully implemented and its
// factors/offsets persist in NVS via Sensors):
//   CAL            enter CAL mode (MAINT only)
//   TARE <k>       tare bin k with the bin empty
//   CALW <k> <g>   with a known weight of <g> grams sitting in bin k,
//                  compute + store bin k's calibration factor
//   CALSHOW        print all factors + offsets + live weights
//   DONE           leave CAL mode
void handleSerial() {
  if (!Serial.available()) return;
  String line = Serial.readStringUntil('\n');
  line.trim();
  if (line.length() == 0) return;

  if (calMode) {
    if (line == "DONE") {
      calMode = false;
      Serial.println("[CAL] done — factors/offsets are stored in NVS");
    } else if (line == "CALSHOW") {
      for (uint8_t k = 0; k < 4; ++k) {
        float w = 0;
        bool ok = sensors.binWeightG(k, w);
        Serial.printf("[CAL] bin %u factor=%.2f offset=%ld weight=%s\n", k,
                      sensors.calFactor(k), sensors.tareOffset(k),
                      ok ? String(w, 1).c_str() : "NOT READY");
      }
    } else if (line.startsWith("TARE ")) {
      int k = line.substring(5).toInt();
      if (k < 0 || k > 3) { Serial.println("[CAL] bin must be 0..3"); return; }
      Serial.printf("[CAL] taring bin %d (bin must be EMPTY)...\n", k);
      if (sensors.tareBin(static_cast<uint8_t>(k)))
        Serial.printf("[CAL] bin %d offset=%ld stored\n", k,
                      sensors.tareOffset(static_cast<uint8_t>(k)));
      else
        Serial.printf("[CAL] bin %d NOT READY — check HX711 wiring\n", k);
    } else if (line.startsWith("CALW ")) {
      int sp = line.indexOf(' ', 5);
      if (sp < 0) { Serial.println("[CAL] usage: CALW <k> <grams>"); return; }
      int k = line.substring(5, sp).toInt();
      float grams = line.substring(sp + 1).toFloat();
      if (k < 0 || k > 3 || grams <= 0) {
        Serial.println("[CAL] usage: CALW <0..3> <grams>0>");
        return;
      }
      float reading = 0;
      if (!sensors.binWeightG(static_cast<uint8_t>(k), reading) ||
          reading <= 0) {
        Serial.println("[CAL] scale not ready or no weight seen — "
                       "TARE first, then place the known weight");
        return;
      }
      // reading = raw / factor_old  =>  factor_new = reading * factor_old / grams
      float f = reading * sensors.calFactor(static_cast<uint8_t>(k)) / grams;
      sensors.setCalFactor(static_cast<uint8_t>(k), f);
      float check = 0;
      sensors.binWeightG(static_cast<uint8_t>(k), check);
      Serial.printf("[CAL] bin %d factor=%.2f stored; check reading=%.1f g "
                    "(target %.1f g)\n", k, f, check, grams);
    } else {
      Serial.println("[CAL] commands: TARE <k> | CALW <k> <grams> | "
                     "CALSHOW | DONE");
    }
    return;
  }

  if (line == "STATUS") {
    Serial.printf("state=%s theta=%.2f homed=%d fill=[%.0f %.0f %.0f %.0f]\n",
                  discStateName(state), disc.thetaDeg(), disc.isHomed(),
                  fillCache[0], fillCache[1], fillCache[2], fillCache[3]);
  } else if (line == "FILL") {
    refreshFillCache();
    Serial.printf("fill_pct=[%.1f %.1f %.1f %.1f]\n", fillCache[0],
                  fillCache[1], fillCache[2], fillCache[3]);
  } else if (line == "WEIGHT") {
    for (uint8_t k = 0; k < 4; ++k) {
      float w = 0;
      bool ok = sensors.binWeightG(k, w);
      Serial.printf("bin %u weight=%s\n", k,
                    ok ? String(w, 1).c_str() : "NOT READY");
    }
  } else if (line == "CAL") {
    if (state == DiscState::MAINT) {
      calMode = true;
      Serial.println("[CAL] mode: TARE <k> (empty bin) -> place known "
                     "weight -> CALW <k> <grams> | CALSHOW | DONE");
    } else {
      Serial.println("[CAL] only available in MAINT (open the service door)");
    }
  } else if (line == "HOME") {
    if (state == DiscState::MAINT || state == DiscState::IDLE)
      startHomingRecovery(DiscState::IDLE);
  } else if (line == "CLEAR") {
    if (state == DiscState::FAULT || state == DiscState::REJECT_HOLD)
      startHomingRecovery(DiscState::IDLE);
  } else if (line.startsWith("JOG ")) {
    if (state == DiscState::MAINT) {
      float d = line.substring(4).toFloat();
      if (d > 45.0f) d = 45.0f;   // MAINT slow jog: bounded increments
      if (d < -45.0f) d = -45.0f;
      disc.clearEstop();
      disc.jogDeg(d);
    }
  }
}
