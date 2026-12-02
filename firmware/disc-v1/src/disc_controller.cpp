#include "disc_controller.h"

#include "config.h"

static float radToDeg(float r) { return r * 57.2957795f; }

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

float DiscController::motorDegNow(bool& ok) {
  float d = 0;
  ok = sensors_.readMotorDeg(d);
  return d;
}

bool DiscController::startHoming() {
  if (status_ == DiscStatus::ESTOP || isMoving()) return false;
  fault_ = MotionFault::NONE;
  status_ = DiscStatus::HOMING;
  homed_ = false;
  digitalWrite(pinEnable_, LOW);
  // docs/04 HOME mode: rotate CCW at low speed until the hall index.
  // CCW = theta increasing = positive steps (STEPPER_DIR_INVERTED absorbs
  // the as-built wiring choice). Worst case is one full disc turn.
  float seekStepsS = HOMING_DEG_PER_SEC * map_.stepsPerDeg();
  stepper_.setMaxSpeed(seekStepsS);
  stepper_.move(0x7FFFFFFFL);  // continuous seek; tick() stops at the index
  motionStartMs_ = millis();
  sanityPrimed_ = false;
  return true;
}

bool DiscController::moveTo(float targetDeg) {
  if (!homed_ || isMoving() || status_ == DiscStatus::ESTOP) return false;
  float delta = map_.shortestDelta(theta_, PoseMap::norm360(targetDeg));
  if (fabsf(delta) < map_.degreesPerStep() / 2.0f) {
    // Already there: run the verify path so callers still get a checked pose.
    moveFromTheta_ = theta_;
    moveToTheta_ = PoseMap::norm360(targetDeg);
    bool ok = false;
    moveStartMotorDeg_ = motorDegNow(ok);
    encoderTravelDeg_ = 0.0f;
    sanityPrimed_ = false;
    settling_ = true;
    settleStartMs_ = millis();
    status_ = DiscStatus::MOVING;
    motionStartMs_ = millis();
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
  bool ok = false;
  moveStartMotorDeg_ = motorDegNow(ok);
  moveStartSteps_ = stepper_.currentPosition();
  stepper_.move(steps);
  motionStartMs_ = millis();
  jamAboveSinceMs_ = 0;
  settling_ = false;
  sanityPrimed_ = false;
  encoderTravelDeg_ = 0.0f;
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
    if (sensors_.hallHomeActive()) {
      stepper_.stop();
      stepper_.setCurrentPosition(0);
      theta_ = POSE_HOME_DEG;  // the Hall index IS theta = 90 (docs/06 §1)
      homed_ = true;
      bool ok = false;
      moveStartMotorDeg_ = motorDegNow(ok);
      status_ = DiscStatus::IDLE;
      digitalWrite(pinEnable_, HIGH);
    }
    return;
  }

  // ---- settling + encoder verify ----------------------------------------
  if (settling_) {
    if (now - settleStartMs_ >= SETTLE_MS) {
      settling_ = false;
      // Verify: encoder-implied disc travel vs commanded travel.
      bool ok = false;
      float motorNow = motorDegNow(ok);
      if (!ok || !sensors_.encoderOk()) {
        raiseFault(MotionFault::ENCODER);
        emergencyStop();
        return;
      }
      // Final encoder sample, then compare accumulated travel (disc frame)
      // against the pose we commanded.
      if (sanityPrimed_) {
        encoderTravelDeg_ += Sensors::motorDeltaToDiscDeg(
            lastSanityMotorDeg_, motorNow, GEAR_RATIO);
      }
      float err = fabsf(map_.shortestDelta(
          PoseMap::norm360(moveFromTheta_ + encoderTravelDeg_), moveToTheta_));
      if (err > ENCODER_VERIFY_TOL_DEG) {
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
  theta_ = PoseMap::norm360(
      moveFromTheta_ +
      (stepper_.currentPosition() - moveStartSteps_) * map_.degreesPerStep());

  if (now - motionStartMs_ > MOVE_TIMEOUT_MS) {
    emergencyStop();
    raiseFault(MotionFault::TIMEOUT);
    return;
  }

  // Encoder sanity (docs/06 §6): disc-frame angle delta per 50 ms < 6 deg.
  if (!sanityPrimed_ || now - lastSanityMs_ >= 50) {
    bool ok = false;
    float m = motorDegNow(ok);
    if (!ok) {
      emergencyStop();
      raiseFault(MotionFault::ENCODER);
      return;
    }
    if (sanityPrimed_) {
      float dSigned = Sensors::motorDeltaToDiscDeg(lastSanityMotorDeg_, m,
                                                   GEAR_RATIO);
      encoderTravelDeg_ += dSigned;
      float dDisc = fabsf(dSigned);
      if (dDisc > ENCODER_SANITY_DEG_PER_50MS) {
        emergencyStop();
        raiseFault(MotionFault::ENCODER);
        return;
      }
    }
    lastSanityMotorDeg_ = m;
    lastSanityMs_ = now;
    sanityPrimed_ = true;

    // Jam guard (docs/07 #8): current above threshold, sustained.
    float amps = 0;
    if (sensors_.readCurrentA(amps)) {
      if (amps > JAM_CURRENT_A) {
        if (jamAboveSinceMs_ == 0) jamAboveSinceMs_ = now;
        if (now - jamAboveSinceMs_ >= JAM_SUSTAIN_MS) {
          emergencyStop();
          raiseFault(MotionFault::JAM);
          return;
        }
      } else {
        jamAboveSinceMs_ = 0;
      }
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
