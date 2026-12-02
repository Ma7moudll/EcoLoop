#include "disc_controller.h"

#include "config.h"

static float radToDeg(float r) { return r * 57.2957795f; }
static float degToRad(float d) { return d * 0.0174532925f; }

DiscController::DiscController(uint8_t pinStep, uint8_t pinDir,
                               uint8_t pinEnable, const PoseMap& map,
                               Sensors& sensors)
    : stepper_(AccelStepper::DRIVER, pinStep, pinDir),
      pinEnable_(pinEnable),
      map_(map),
      sensors_(sensors) {}

void DiscController::begin() {
  pinMode(pinEnable_, OUTPUT);
  digitalWrite(pinEnable_, HIGH);  // driver disabled until a motion starts
  float cruiseStepsS = radToDeg(PROFILE_CRUISE_RAD_S) * map_.stepsPerDeg();
  float accelStepsS2 = radToDeg(PROFILE_ACCEL_RAD_S2) * map_.stepsPerDeg();
  stepper_.setMaxSpeed(cruiseStepsS);
  stepper_.setAcceleration(accelStepsS2);
  if (STEPPER_DIR_INVERTED) stepper_.setPinsInverted(true, false, false);
}

uint32_t DiscController::expectedMoveMs(float deltaDeg) const {
  float theta = fabsf(degToRad(deltaDeg));       // rad
  float a = PROFILE_ACCEL_RAD_S2, w = PROFILE_CRUISE_RAD_S;
  float t;
  if (theta >= (w * w) / a) {
    t = theta / w + w / a;                       // trapezoid (reaches cruise)
  } else {
    t = 2.0f * sqrtf(theta / a);                 // triangular
  }
  return static_cast<uint32_t>(t * 1000.0f);
}

bool DiscController::pathCrossesHome(float fromDeg, float deltaDeg,
                                     float& crossAtDeg) const {
  // Travel from move start (signed, along the direction of motion) at
  // which theta passes POSE_HOME_DEG; valid only if within the move.
  float rel = PoseMap::norm360(POSE_HOME_DEG - fromDeg);  // CCW distance
  if (deltaDeg >= 0) {
    if (rel <= deltaDeg) { crossAtDeg = rel; return true; }
  } else {
    float cw = 360.0f - rel;  // CW distance to the same index
    if (rel == 0.0f) cw = 0.0f;
    if (cw <= -deltaDeg) { crossAtDeg = cw; return true; }
  }
  return false;
}

bool DiscController::startHoming() {
  if (status_ == DiscStatus::ESTOP || isMoving()) return false;
  fault_ = MotionFault::NONE;
  status_ = DiscStatus::HOMING;
  homed_ = false;
  digitalWrite(pinEnable_, LOW);
  // Rotate CCW at low speed until the limit-switch index (theta = 90).
  // CCW = theta increasing = positive steps (STEPPER_DIR_INVERTED absorbs
  // the as-built wiring choice). Worst case is one full disc turn.
  float seekStepsS = HOMING_DEG_PER_SEC * map_.stepsPerDeg();
  stepper_.setMaxSpeed(seekStepsS);
  stepper_.move(0x7FFFFFFFL);  // continuous seek; tick() stops at the index
  motionStartMs_ = millis();
  return true;
}

bool DiscController::moveTo(float targetDeg) {
  if (!homed_ || isMoving() || status_ == DiscStatus::ESTOP) return false;
  float delta = map_.shortestDelta(theta_, PoseMap::norm360(targetDeg));
  if (fabsf(delta) < map_.degreesPerStep() / 2.0f) {
    // Already there: run the settle/verify path so callers still get a
    // checked pose (HOME arrival check applies if the target is HOME).
    moveFromTheta_ = theta_;
    moveToTheta_ = PoseMap::norm360(targetDeg);
    crossCheckArmed_ = false;
    settling_ = true;
    settleStartMs_ = millis();
    status_ = DiscStatus::MOVING;
    motionStartMs_ = millis();
    watchdogLimitMs_ = MOVE_TIMEOUT_MS;
    return true;
  }
  startSteps(map_.stepsForDelta(delta), theta_, PoseMap::norm360(targetDeg));
  return true;
}

bool DiscController::jogDeg(float deltaDeg) {
  if (isMoving()) return false;
  if (status_ == DiscStatus::ESTOP) status_ = DiscStatus::UNHOMED;
  int32_t steps = map_.stepsForDelta(deltaDeg);
  if (steps == 0) return true;
  startSteps(steps, theta_, PoseMap::norm360(theta_ + deltaDeg));
  return true;
}

void DiscController::startSteps(int32_t steps, float fromTheta, float toTheta) {
  fault_ = MotionFault::NONE;
  moveSign_ = (steps >= 0) ? 1.0f : -1.0f;
  float cruiseStepsS = radToDeg(PROFILE_CRUISE_RAD_S) * map_.stepsPerDeg();
  stepper_.setMaxSpeed(cruiseStepsS);
  digitalWrite(pinEnable_, LOW);
  moveFromTheta_ = fromTheta;
  moveToTheta_ = toTheta;
  moveStartSteps_ = stepper_.currentPosition();
  stepper_.move(steps);
  motionStartMs_ = millis();
  float deltaDeg = fabsf(static_cast<float>(steps) * map_.degreesPerStep());
  watchdogLimitMs_ = static_cast<uint32_t>(
      expectedMoveMs(deltaDeg) * WATCHDOG_MARGIN) + WATCHDOG_SLACK_MS;
  if (watchdogLimitMs_ > MOVE_TIMEOUT_MS) watchdogLimitMs_ = MOVE_TIMEOUT_MS;
  settling_ = false;
  // Arm the HOME-index cross-check if this move's path crosses theta=90.
  float deltaSigned = map_.shortestDelta(fromTheta, toTheta);
  float crossAt = 0.0f;
  crossSeen_ = false;
  crossCheckArmed_ = pathCrossesHome(fromTheta, deltaSigned, crossAt);
  if (crossCheckArmed_) crossWindowEndDeg_ = crossAt + INDEX_TOL_DEG;
  status_ = DiscStatus::MOVING;
}

void DiscController::tick() {
  if (status_ != DiscStatus::HOMING && status_ != DiscStatus::MOVING) return;
  uint32_t now = millis();

  // ---- homing seek -------------------------------------------------------
  if (status_ == DiscStatus::HOMING) {
    stepper_.run();
    if (now - motionStartMs_ > HOMING_TIMEOUT_MS) {
      emergencyStop();
      raiseFault(MotionFault::TIMEOUT);
      return;
    }
    if (sensors_.homeIndexActive()) {
      stepper_.stop();
      stepper_.setCurrentPosition(0);
      theta_ = POSE_HOME_DEG;  // the limit-switch index IS theta = 90
      homed_ = true;
      status_ = DiscStatus::IDLE;
      digitalWrite(pinEnable_, HIGH);
    }
    return;
  }

  // ---- settling + HOME arrival verify -------------------------------------
  if (settling_) {
    if (now - settleStartMs_ >= SETTLE_MS) {
      settling_ = false;
      // A move ENDING at HOME must find the index switch active; this is
      // the variant's only absolute position verification (no encoder).
      if (fabsf(map_.shortestDelta(moveToTheta_, POSE_HOME_DEG)) <
              INDEX_TOL_DEG &&
          !sensors_.homeIndexActive()) {
        raiseFault(MotionFault::LOST_POS);
        emergencyStop();
        return;
      }
      theta_ = moveToTheta_;
      finishOk();
    }
    return;
  }

  // ---- active motion ------------------------------------------------------
  stepper_.run();
  float travelledDeg =
      (stepper_.currentPosition() - moveStartSteps_) * map_.degreesPerStep();
  theta_ = PoseMap::norm360(moveFromTheta_ + travelledDeg);

  // Step-time watchdog: the trapezoid must complete near its expected
  // time. (AccelStepper is open-loop; this catches hangs, not stalls —
  // stalls are the cross-check's job, below.)
  if (now - motionStartMs_ > watchdogLimitMs_) {
    emergencyStop();
    raiseFault(MotionFault::TIMEOUT);
    return;
  }

  // HOME-index cross-check: if the path crosses theta=90, the switch must
  // trip by (crossing + INDEX_TOL_DEG) of travel. No trip = the disc is
  // not where the step count says it is (probable stall / slip / jam).
  if (crossCheckArmed_ && !crossSeen_) {
    if (sensors_.homeIndexActive()) {
      crossSeen_ = true;
    } else if (fabsf(travelledDeg) > crossWindowEndDeg_) {
      emergencyStop();
      raiseFault(MotionFault::JAM);
      return;
    }
  }

  if (stepper_.distanceToGo() == 0) {
    settling_ = true;
    settleStartMs_ = now;
  }
}

void DiscController::finishOk() {
  status_ = DiscStatus::IDLE;
  digitalWrite(pinEnable_, HIGH);  // de-energize at rest (thermal)
}

void DiscController::raiseFault(MotionFault f) {
  if (fault_ == MotionFault::NONE) fault_ = f;
}

void DiscController::emergencyStop() {
  stepper_.stop();
  digitalWrite(pinEnable_, HIGH);
  if (status_ != DiscStatus::ESTOP) {
    // Position is no longer trusted after an e-stop mid-motion.
    if (isMoving()) homed_ = false;
    status_ = DiscStatus::ESTOP;
  }
  settling_ = false;
}

void DiscController::clearEstop() {
  status_ = homed_ ? DiscStatus::IDLE : DiscStatus::UNHOMED;
  fault_ = MotionFault::NONE;
}
