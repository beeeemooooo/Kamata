#pragma once
// 0x210F08 over the car record: the response of the steering value to the pad's steering byte (steering.h has the arithmetic), then the steering
// angle rate of the car's steering mode: the original ends by jumping into 0x20FFA8, mode 0 and mode 1 each into an entry of its own. The fields are
// named in docs/behaviour/car-fields.tsv.
#include <cstdint>

#include "sim/car_record.h"
#include "sim/steering.h"

namespace kamata::sim {

// `steeringRate(mode)` is the entry of 0x20FFA8 that mode names (0 or 1), called last, once the car's fields are stored; for any other mode the
// original returns and the stage calls nothing. It works on the car and returns nothing the stage reads.
// `direct`: an absolute wheel's linear response with no ramp (steering.h; ours, the original always ramps).
template <class SteeringRate>
void stepCarSteeringResponse(Car& car, std::int8_t input, float timeStep, SteeringRate&& steeringRate, bool direct = false) {
  const SteeringTuning tuning{car.negativeScale, car.positiveScale, car.negativeStep, car.positiveStep};
  const SteeringResult out = steeringResponse(tuning, input, timeStep, car.steeringValue, direct);
  car.negativeLimit = out.negativeLimit;
  car.positiveLimit = out.positiveLimit;
  car.steeringValue = out.value;
  car.normalised = out.normalised;
  if (car.pulseMode == 0 || car.pulseMode == 1) steeringRate(car.pulseMode);
}

}  // namespace kamata::sim
