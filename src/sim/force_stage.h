#pragma once
// 0x210E70 over the car record and the handling data it points at: the demand made of the first wheel's spread vector (its y and z lanes) against the limit the
// handling allows, as a fraction of it (force_limit.h has the arithmetic). The fields are named in docs/behaviour/car-fields.tsv.
#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/force_limit.h"
#include "sim/handling_record.h"

namespace kamata::sim {

// `limitScale` is the game's float the limit is scaled by. The result goes to the car's `ratio`.
inline void stepCarForceRatio(Car& car, const CarBody& body, const Handling& handling, float limitScale) {
  const Wheel& wheel = car.wheels[0];
  car.ratio = limitedForceRatio(car.localAcceleration.z, body.mass, wheel.spreadInput.y, wheel.spreadInput.z, limitScale, handling.limitFactor);
}

}  // namespace kamata::sim
