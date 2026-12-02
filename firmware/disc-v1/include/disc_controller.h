// =============================================================================
// DiscController — the mechanism abstraction for the SCWT rotary disc.
//
// FSM -> DiscController (HERE) -> TB6600 -> NEMA 23 + 1:5 planetary.
// Non-blocking: moveTo()/startHoming() start motion; tick() drives it.
// Position authority: step tracking referenced to the Hall HOME index
// (theta = 90). The AS5600 (motor shaft, 1:5) verifies motion relatively —
// see sensors.h for why it cannot be the absolute reference.
//
// Safeguards implemented here (docs/06 §6, docs/04 §3, docs/07):
//   - encoder sanity: |disc-frame delta| per 50 ms must be < 6 deg
//   - post-move encoder verify within ENCODER_VERIFY_TOL_DEG after settle
//   - jam: current > JAM_CURRENT_A sustained JAM_SUSTAIN_MS while moving
//   - every move bounded by MOVE_TIMEOUT_MS / HOMING_TIMEOUT_MS
// =============================================================================
#pragma once
#include <AccelStepper.h>

#include "pose_map.h"
#include "sensors.h"

enum class DiscStatus : uint8_t { UNHOMED, HOMING, IDLE, MOVING, ESTOP };
enum class MotionFault : uint8_t { NONE, ENCODER, LOST_POS, JAM, TIMEOUT };

class DiscController {
 public:
  DiscController(uint8_t pinStep, uint8_t pinDir, uint8_t pinEnable,
                 const PoseMap& map, Sensors& sensors);

  void begin();
  bool startHoming();            // CCW seek of the Hall index (docs/04 HOME)
  bool moveTo(float targetDeg);  // shortest path, trapezoid (docs/06 §2/§4)
  // Raw relative jog — recovery/MAINT only (jam reverse, docs/07 #8; slow
  // jog, docs/04 MAINT). Does not require homed; callers must re-HOME
  // before any absolute move afterwards.
  bool jogDeg(float deltaDeg);
  float lastMoveSign() const { return moveSign_; }
  void tick();
  void emergencyStop();
  void clearEstop();

  DiscStatus status() const { return status_; }
  bool isMoving() const {
    return status_ == DiscStatus::MOVING || status_ == DiscStatus::HOMING;
  }
  bool isHomed() const { return homed_; }
  bool stationary() const { return !isMoving(); }
  float thetaDeg() const { return theta_; }
  // Fault raised by the last/current motion (cleared when a new motion starts).
  MotionFault fault() const { return fault_; }
  void clearFault() { fault_ = MotionFault::NONE; }

 private:
  void startSteps(int32_t steps, float fromTheta, float toTheta);
  void finishOk();
  void raiseFault(MotionFault f);
  float motorDegNow(bool& ok);

  AccelStepper stepper_;
  uint8_t pinEnable_;
  const PoseMap& map_;
  Sensors& sensors_;
  DiscStatus status_ = DiscStatus::UNHOMED;
  MotionFault fault_ = MotionFault::NONE;
  bool homed_ = false;
  float theta_ = 0.0f;        // tracked disc angle (deg, machine frame)
  float moveFromTheta_ = 0.0f, moveToTheta_ = 0.0f;
  float moveSign_ = 0.0f;
  float moveStartMotorDeg_ = 0.0f;
  int32_t moveStartSteps_ = 0;
  uint32_t motionStartMs_ = 0;
  uint32_t lastSanityMs_ = 0;
  float lastSanityMotorDeg_ = 0.0f;
  bool sanityPrimed_ = false;
  // Disc-frame travel accumulated from per-50 ms encoder samples. Per-sample
  // motor motion is < 36 deg of disc travel, so each sample's shortest-path
  // delta is unambiguous even though a whole 135 deg move wraps the
  // single-turn encoder almost twice.
  float encoderTravelDeg_ = 0.0f;
  uint32_t jamAboveSinceMs_ = 0;
  uint32_t settleStartMs_ = 0;
  bool settling_ = false;
};
