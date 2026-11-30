#pragma once
// 0x204A80 over the records: a push across the course from the car's slip (lateral_push.h has the arithmetic). The fields it reads and
// writes are named in docs/behaviour/car-fields.tsv. The words the original leaves in its work record are read by nothing and are not kept
// (behaviour/scratch-census.md).
#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/lateral_push.h"

namespace kamata::sim {

// The car's direction is the x and z of its local velocity; its matrix is `fromCar`. The car takes the flag, the angle and the pushed vector.
template <class Table>
void stepLateralPush(Car& car, const CarBody& body, const LateralPushConstants& constants, Table table) {
  LateralPushInputs in{};
  in.slip = car.slip;
  in.factor = body.mass;
  in.speed = car.speed;
  in.directionX = car.localVelocity.x;
  in.directionZ = car.localVelocity.z;
  in.frame = car.fromCar;
  in.constants = constants;
  const LateralPush out = lateralPush(in, table);
  car.largePush = out.large ? 1u : 0u;
  car.velocityBearing = out.angle;
  car.pull = out.result;
}

}  // namespace kamata::sim
