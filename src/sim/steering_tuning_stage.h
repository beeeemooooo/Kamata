#pragma once
// 0x20A0B8 (the second entry of 0x20A090) over the car record: the steering tuning the car gets from its speed and the handling data it points at
// (steering_tuning.h has the arithmetic). It reads `speed` and `ratio` (the lateral value of the kernel) and stores the rate, the bias, the magnitude and
// the four numbers 0x210F08 reads (`negativeScale`, `positiveScale`, `negativeStep`, `positiveStep`). The first entry, 0x20A090, is a function of values
// and its kernel is its stage.
#include "sim/car_record.h"
#include "sim/handling_record.h"
#include "sim/steering_tuning.h"

namespace kamata::sim {

inline void stepCarSteeringTuning(Car& car, const Handling& handling, float timeStep) {
  const SteeringTuningValues out = steeringTuningFor(handling, car.speed, car.ratio, timeStep);
  car.rate = out.rate;
  car.bias = out.bias;
  car.negativeScale = out.steering.negativeScale;
  car.positiveScale = out.steering.positiveScale;
  car.magnitude = out.magnitude;
  car.negativeStep = out.steering.negativeStep;
  car.positiveStep = out.steering.positiveStep;
}

}  // namespace kamata::sim
