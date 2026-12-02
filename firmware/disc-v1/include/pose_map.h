// =============================================================================
// PoseMap — the disc calibration layer. The ONLY place where sectors map to
// angles/steps (mirrors rotary-v2's BinMap pattern). Firmware logic never
// touches raw steps.
//
// Canonical table (docs/06 §2, single source):
//   theta_dep(k) = (45 - 90k) mod 360   k=0 Metal 45, k=1 Wood 315,
//                                       k=2 Plastic 225, k=3 Paper 135
//   theta_drop   = 0 for all k (universal drop pose)
//   HOME         = 90 (Hall index)
// Sector k centre-line sits at machine angle theta + 90k (docs/06 §1).
// =============================================================================
#pragma once
#include <Arduino.h>

class PoseMap {
 public:
  PoseMap(float stepsPerRevDisc, float depBaseDeg, float depStepDeg,
          float dropDeg, float homeDeg);

  float thetaDep(uint8_t k) const;   // deposit pose for sector k (0..3)
  float thetaDrop() const { return dropDeg_; }
  float thetaHome() const { return homeDeg_; }

  // Shortest signed path current->target in degrees (±180). docs/06 §2:
  // the controller always moves the shortest angular path.
  float shortestDelta(float currentDeg, float targetDeg) const;
  // Whole disc steps for a signed delta (rounded).
  int32_t stepsForDelta(float deltaDeg) const;
  float degreesPerStep() const { return 360.0f / stepsPerRev_; }
  float stepsPerDeg() const { return stepsPerRev_ / 360.0f; }
  static float norm360(float a);

 private:
  float stepsPerRev_;
  float depBaseDeg_, depStepDeg_, dropDeg_, homeDeg_;
};
