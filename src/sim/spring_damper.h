#pragma once
// 0x208A58: the spring and the damper of one wheel (docs/behaviour/fields-wheel.md; the role is assumed from the arithmetic).
// A pure function of values (plan 6.1); the guest offsets are in tests/v1/thunks/wheel_fields.h.
#include <cstdint>

namespace kamata::sim {

struct SpringDamperForces {
  float spring;
  float damper;
  float total;
  bool publishTotal;  // the original also copies the total to a second field of the record when the wheel is at its limit
};

// spring = -(springRate * (travelMax - travel)); damper = travelRate times the rising or the falling coefficient (the rising
// one only when the rate is above zero); total = spring + damper. `atLimitFlag` is the wheel's at-limit word (wheel_travel.h
// writes it), passed through as a bool.
inline SpringDamperForces springDamper(float travelMax, float travel, float springRate, float travelRate,
                                       float risingCoefficient, float fallingCoefficient, std::uint32_t atLimitFlag) {
  const float spring = -(springRate * (travelMax - travel));
  const float coefficient = 0.0f < travelRate ? risingCoefficient : fallingCoefficient;
  const float damper = coefficient * travelRate;
  return {spring, damper, spring + damper, atLimitFlag != 0};
}

}  // namespace kamata::sim
