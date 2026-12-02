// =============================================================================
// DiscController (disc-onhand) — the mechanism abstraction for the SCWT
// rotary disc on the on-hand drivetrain.
//
// FSM -> DiscController (HERE) -> A4988 -> NEMA 17, DIRECT DRIVE (1:1).
// Non-blocking: moveTo()/startHoming() start motion; tick() drives it.
// Position authority: step tracking referenced to the limit-switch HOME
// index (theta = 90) — the same pattern as disc-v1, with a mechanical
// switch instead of the Hall sensor.
//
// Safeguards — REDUCED vs disc-v1, because this build has NO encoder and
// NO current sensor (docs/rotary-onhand.md §5 states this plainly):
//   - step-time watchdog: a move must finish within its trapezoid time
//     x WATCHDOG_MARGIN + slack, and within MOVE_TIMEOUT_MS overall
//     (fault TIMEOUT) — catches controller/driver hangs.
//   - HOME-index cross-check: a move whose path crosses theta = 90 must
//     trip the limit switch within INDEX_TOL_DEG of the crossing point
//     (fault JAM — probable stall/slip); a move ENDING at HOME must find
//     the switch active after settle (fault LOST_POS).
//   - a stall on a move that neither crosses nor ends at HOME is NOT
//     detectable in this variant (open-loop steps always "complete").
//     That is the honest cost of removing the encoder; the upgrade path
//     back is firmware/disc-v1's drivetrain.
// =============================================================================
#pragma once
#include <AccelStepper.h>

#include "pose_map.h"
#include "sensors.h"

enum class DiscStatus : uint8_t { UNHOMED, HOMING, IDLE, MOVING, ESTOP };
enum class MotionFault : uint8_t { NONE, LOST_POS, JAM, TIMEOUT };

class DiscController {
 public:
  DiscController(uint8_t pinStep, uint8_t pinDir, uint8_t pinEnable,
                 const PoseMap& map, Sensors& sensors);

  void begin();
  bool startHoming();            // CCW seek of the limit-switch index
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
  // Expected trapezoid duration (ms) for a move of deltaDeg at the
  // configured profile — the watchdog's reference.
  uint32_t expectedMoveMs(float deltaDeg) const;
  bool pathCrossesHome(float fromDeg, float deltaDeg, float& crossAtDeg) const;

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
  int32_t moveStartSteps_ = 0;
  uint32_t motionStartMs_ = 0;
  uint32_t watchdogLimitMs_ = 0;
  uint32_t settleStartMs_ = 0;
  bool settling_ = false;
  // HOME-index cross-check state for the current move.
  bool crossCheckArmed_ = false;
  bool crossSeen_ = false;
  float crossWindowEndDeg_ = 0.0f;  // travel (deg from move start) by which
                                    // the switch must have tripped
};

