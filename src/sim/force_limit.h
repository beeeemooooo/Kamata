#pragma once
// 0x210E70: a demanded force limited to a maximum, as a fraction of that maximum (the role is assumed from the arithmetic).
// A pure function of values; the stage that fills it from the car is stepCarForceRatio (force_stage.h).

namespace kamata::sim {

// demand = (((-demandFactor0) * demandFactor1) * demandFactor2) / demandDivisor
// limit  = ((limitBase * 0.5) * limitScale) * limitFactor     (the original passes the same record field as demandFactor1
//                                                              and limitBase)
// The result is sign(demand) * min(|demand|, limit) / limit: in [-1, 1] for a positive limit. A zero limit or divisor gives
// Inf or NaN, as plain float does; arithmetic.md 6.4 asks for no guard here.
inline float limitedForceRatio(float demandFactor0, float demandFactor1, float demandFactor2, float demandDivisor,
                               float limitScale, float limitFactor) {
  const float limit = ((demandFactor1 * 0.5f) * limitScale) * limitFactor;
  const float demand = (((-demandFactor0) * demandFactor1) * demandFactor2) / demandDivisor;
  float magnitude = demand;
  if (magnitude < 0.0f) magnitude = -magnitude;
  if (limit < magnitude) magnitude = limit;
  if (demand < 0.0f) magnitude = -magnitude;
  return magnitude / limit;
}

}  // namespace kamata::sim
