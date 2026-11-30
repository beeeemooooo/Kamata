#pragma once
// 0x20A090 (both entries): the steering tuning the car gets from its speed, which 0x210F08 (steering.h) then uses. The first entry,
// 0x20A090, is the blend `(bias * (1 - t) + t) * rate`; the second, 0x20A0B8, sets the car's tuning from the speed and a handling
// record. The roles are assumed from the arithmetic; the names say what each value does in it. A pure function of values; where
// the values live is in src/sim/steering_tuning_stage.h and docs/behaviour/fields-car.md.
#include "sim/handling_record.h"
#include "sim/steering.h"

namespace kamata::sim {

// 0x20A090: the blend of `bias` toward 1 by `t`, scaled by `rate`.
inline float speedBlend(float rate, float bias, float t) { return (bias * (1.0f - t) + t) * rate; }

struct SteeringTuningValues {
  float rate;
  float bias;
  float magnitude;
  SteeringTuning steering;  // what steeringResponse reads
};

namespace steering_tuning_detail {
constexpr float kSpeedDivisor = 5.0f;
}  // namespace steering_tuning_detail

// 0x20A0B8. `speed` is the car's speed value, `lateral` its lateral value, `dt` the time step.
inline SteeringTuningValues steeringTuningFor(const Handling& data, float speed, float lateral, float dt) {
  using namespace steering_tuning_detail;
  SteeringTuningValues out{};
  const float limited = data.speedCap < speed ? data.speedCap : speed;
  out.rate = (limited / kSpeedDivisor) * dt;
  if (speed < data.speedCap) {
    const float remaining = 1.0f - speed / data.speedCap;
    out.bias = remaining * remaining;
  } else {
    out.bias = 0.0f;
  }
  const float t = 0.0f < lateral ? data.base + data.lateralGain * lateral : data.base;
  const float blended = speedBlend(out.rate, out.bias, t);
  out.magnitude = blended;
  out.steering.negativeScale = blended;
  out.steering.positiveScale = -blended;
  out.steering.negativeStep = (blended * dt) / data.response;
  out.steering.positiveStep = (-blended * dt) / data.response;
  return out;
}

}  // namespace kamata::sim
