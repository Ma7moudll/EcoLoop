#include "pose_map.h"

PoseMap::PoseMap(float stepsPerRevDisc, float depBaseDeg, float depStepDeg,
                 float dropDeg, float homeDeg)
    : stepsPerRev_(stepsPerRevDisc),
      depBaseDeg_(depBaseDeg),
      depStepDeg_(depStepDeg),
      dropDeg_(dropDeg),
      homeDeg_(homeDeg) {}

float PoseMap::thetaDep(uint8_t k) const {
  return norm360(depBaseDeg_ - depStepDeg_ * static_cast<float>(k & 3));
}

float PoseMap::shortestDelta(float currentDeg, float targetDeg) const {
  float d = norm360(targetDeg - currentDeg);
  if (d > 180.0f) d -= 360.0f;
  return d;
}

int32_t PoseMap::stepsForDelta(float deltaDeg) const {
  return static_cast<int32_t>(lroundf(deltaDeg * stepsPerDeg()));
}

float PoseMap::norm360(float a) {
  float r = fmodf(a, 360.0f);
  if (r < 0) r += 360.0f;
  return r;
}
