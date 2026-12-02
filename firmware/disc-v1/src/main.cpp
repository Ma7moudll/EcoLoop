// =============================================================================
// SCWT Station — Rotary DISC (disc-v1) :: firmware entrypoint
//
// Layers:  MQTT layer -> Disc FSM (here) -> DiscController -> TB6600
//          Sensors (AS5600 / INA219 / PCF8574 / JSN-SR04T) feed both.
//
// Architecture (Mahmoud, 2026-12-02): NO Raspberry Pi. The ESP32 joins the
// laptop's LAN and talks MQTT directly (broker + backend + ai-service run
// on the laptop), mirroring firmware/rotary-v2 and docs/mqtt-contract.md.
//
// Choreography: docs/06 §5 states/deadlines in docs/01 canonical order
// (see disc_fsm.h for the ordering note). Faults: docs/07 named codes.
// Recovery rule (docs/06 §6): after any FAULT, motion resumes only via HOME.
// =============================================================================
#include <Arduino.h>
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
static bool dropFlapCycled = false;
static bool dropConfirmed = false;
static uint32_t solenoidOffMs = 0;
static bool mainsFaultPending = false;
static bool recoveringHome = false;  // homing as fault recovery -> then IDLE
static DiscState resumeAfterHome = DiscState::IDLE;
static float fillCache[4] = {-1, -1, -1, -1};
static uint32_t lastHeartbeat = 0, lastTelemetry = 0;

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
  pinMode(PIN_LED_ONBOARD, OUTPUT);
  sensors.begin();
  disc.begin();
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
    if (state != DiscState::IDLE || !disc.isHomed()) return;  // busy: refuse
    strncpy(activeOp, op, sizeof(activeOp) - 1);
    strncpy(activeUser, user, sizeof(activeUser) - 1);
    noDepositRetried = jamRetried = lostPosRetried = false;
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
    // SCWT-order class_id (0=Metal,1=Wood,2=Plastic,3=Paper) also accepted:
    // it already names a sector, so translate it to the sector's class.
    if (classifyClass[0] == 0 && !classifyEmpty) {
      int cid = doc["class_id"] | -1;
      if (cid >= 0 && cid < 4) {
        strncpy(classifyClass, SECTOR_CLASS_NAMES[cid],
                sizeof(classifyClass) - 1);
        classifyClass[0] = tolower(classifyClass[0]);  // "Metal" -> "metal"
        // NOTE: sector is taken from the mapping below by name; for a
        // SCWT-order id the name round-trip yields the same sector except
        // Wood, whose model name is "other" — handled by sectorOverride.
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

  // E-stop sense: hardware cuts driver power directly; firmware mirrors it
  // into a stopped, faulted state (docs/03 e-stop; code note in disc_fsm.h).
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

  // Status LED: green idle, blue busy, amber hold, red fault.
  static uint32_t ledMs = 0;
  if (millis() - ledMs > 250) {
    ledMs = millis();
    digitalWrite(PIN_LED_ONBOARD, (ledMs / 500) % 2);
    if (state == DiscState::IDLE) sensors.setLed(false, true, false);
    else if (state == DiscState::REJECT_HOLD) sensors.setLed(true, true, false);
    else if (state == DiscState::FAULT) sensors.setLed(true, false, false);
    else sensors.setLed(false, false, true);
  }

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
          // Homing complete: resume whatever recovery was in flight.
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
          // Nothing seeking yet (e.g. a jam-recovery jog just finished):
          // start the seek now.
          disc.startHoming();
        }
      }
      return;
    }
    case DiscState::IDLE: {
      // Service door open while idle -> MAINT (docs/04): slow jog by serial.
      if (!sensors.doorClosed()) setState(DiscState::MAINT);
      return;
    }
    case DiscState::MAINT: {
      if (sensors.doorClosed()) startHomingRecovery(DiscState::IDLE);
      return;
    }
    case DiscState::OPEN_HATCH: {
      digitalWrite(PIN_SOL_HATCH, HIGH);  // energize = open (config.h)
      if (!sensors.hatchClosed()) {       // interlock confirmed OPEN
        setState(DiscState::ITEM_PRESENT);
        return;
      }
      if (now - stateMs > HATCH_CONFIRM_MS) {
        digitalWrite(PIN_SOL_HATCH, LOW);
        enterFault(fault::HATCH, "critical");
      }
      return;
    }
    case DiscState::ITEM_PRESENT: {
      if (sensors.irIntakeBlocked()) {
        digitalWrite(PIN_SOL_HATCH, LOW);  // close hatch behind the item
        setState(DiscState::CLOSE_HATCH);
        return;
      }
      if (now - stateMs > ITEM_PRESENT_MS) {
        digitalWrite(PIN_SOL_HATCH, LOW);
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
      if (sensors.hatchClosed()) {
        classifyArrived = classifyHold = classifyEmpty = false;
        classifyClass[0] = 0;
        mqttLayer.publishClassifyRequest(activeOp);
        setState(DiscState::CAPTURE);
        return;
      }
      if (now - stateMs > HATCH_CONFIRM_MS)
        enterFault(fault::HATCH, "critical");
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
      // docs/06 §6 safeguard: flap ONLY within 2 deg of 0 and stationary.
      if (disc.isMoving() ||
          fabsf(poseMap.shortestDelta(disc.thetaDeg(), POSE_DROP_DEG)) >
              FLAP_RELEASE_TOL_DEG) {
        enterFault(fault::LOST_POS, "critical");
        return;
      }
      digitalWrite(PIN_SOL_FLAP[activeSector], HIGH);
      solenoidOffMs = now + SOLENOID_PULSE_MS;
      dropFlapCycled = false;
      setState(DiscState::DROP_CONFIRM);
      return;
    }
    case DiscState::DROP_CONFIRM: {
      if (solenoidOffMs && now >= solenoidOffMs) {
        digitalWrite(PIN_SOL_FLAP[activeSector], LOW);
        solenoidOffMs = 0;
      }
      // Flap cycle evidence: return switch opened (flap swung) at least once.
      if (!sensors.flapReturned(activeSector)) dropFlapCycled = true;
      bool throat = sensors.irThroatBlocked();
      if (throat || (dropFlapCycled && sensors.flapReturned(activeSector) &&
                     now - stateMs > SOLENOID_PULSE_MS)) {
        dropConfirmed = throat || dropFlapCycled;
        setState(DiscState::SETTLE);
        if (disc.moveTo(poseMap.thetaHome())) return;
        enterFault(fault::TIMEOUT, "critical");
        return;
      }
      if (now - stateMs > FLAP_CONFIRM_MS && !dropFlapCycled &&
          solenoidOffMs == 0) {
        // docs/07 #10: no flap confirm in 2 s — stop at drop pose, alert.
        enterFault(fault::FLAP, "warn");
        return;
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
      refreshFillCache();
      mqttLayer.publishDepositResult(activeOp, activeUser, modelClass,
                                     activeConf, activeSector, dropConfirmed,
                                     fillCache);
      mqttLayer.publishState(activeOp, "LOG");
      activeOp[0] = 0;
      setState(DiscState::IDLE);
      return;
    }
    case DiscState::REJECT_HOLD: {
      // Item stays in the plenum; hatch remains closed. Attendant clears
      // via clear_hold, or the hold times out back to IDLE (item remains —
      // the next session's ITEM_PRESENT will see it immediately).
      if (now - stateMs > HOLD_TIMEOUT_MS) setState(DiscState::IDLE);
      return;
    }
    case DiscState::FAULT: {
      // Recovery only via HOME (docs/06 §6): clear_hold / serial CLEAR,
      // handled in the hooks above. Door must be closed first.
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
                             "jam: reverse + re-home + retry once");
      disc.clearEstop();
      disc.jogDeg(-disc.lastMoveSign() * JAM_REVERSE_DEG);
      resumeAfterHome = state;  // re-enter the same motion state after HOME
      recoveringHome = true;
      // The HOMING state starts the seek once the jog has finished.
      setState(DiscState::HOMING);
      return;
    }
    if (f == MotionFault::LOST_POS && !lostPosRetried) {
      // docs/07 #7: re-HOME via hall, re-seek; resume the sort if resolved.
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
    const char* sev = "critical";
    if (f == MotionFault::ENCODER) code = fault::ENCODER;
    if (f == MotionFault::LOST_POS) code = fault::LOST_POS;
    if (f == MotionFault::JAM) code = fault::JAM;
    enterFault(code, sev);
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
// CLEAR, FILL. JOG/HOME act only in MAINT or FAULT-cleared contexts.
void handleSerial() {
  if (!Serial.available()) return;
  String line = Serial.readStringUntil('\n');
  line.trim();
  if (line == "STATUS") {
    Serial.printf("state=%s theta=%.2f homed=%d fill=[%.0f %.0f %.0f %.0f]\n",
                  discStateName(state), disc.thetaDeg(), disc.isHomed(),
                  fillCache[0], fillCache[1], fillCache[2], fillCache[3]);
  } else if (line == "FILL") {
    refreshFillCache();
    Serial.printf("fill_pct=[%.1f %.1f %.1f %.1f]\n", fillCache[0],
                  fillCache[1], fillCache[2], fillCache[3]);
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
