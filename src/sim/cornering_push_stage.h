#pragma once
// 0x2023E0 over the car record: the push a car's cornering gives across its direction, from its own velocity (cornering_push.h has the arithmetic). The car
// keeps the velocity in its frame (`localVelocity`), minus the bearing (`velocityBearing`), whether the push was the flat one (`largePush`) and the push as a
// vector (`pull`). The words the original leaves in its work record are read by nothing and are not kept (behaviour/scratch-census.md). The fields are named in
// docs/behaviour/car-fields.tsv.
#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/cornering_push.h"

namespace kamata::sim {

// The three numbers of the tuning record the car's `corneringTuning` word names.
struct CorneringTuning {
  float limit, push, slide;
};

// `tuningOf(ref)` reads the tuning record, `table` the arctangent table. The sine and cosine are the game's, which reduce a large argument: a bearing past
// their range is the caller's trap (core::gameCos).
template <class TuningOf, class Table>
void stepCarCorneringPush(Car& car, const CarBody& body, const CorneringConstants& constants, TuningOf tuningOf, Table table) {
  const CorneringTuning tuning = tuningOf(body.corneringTuning);
  CorneringInputs in{};
  in.velocity = car.velocity;
  in.toFrame = car.frameRotation;
  in.frame = car.fromCar;
  in.factor = body.mass;
  in.speed = car.speed;
  in.limitTune = tuning.limit;
  in.pushTune = tuning.push;
  in.slideTune = tuning.slide;
  in.constants = constants;
  const CorneringPush out = corneringPush(in, table);
  car.localVelocity = out.inFrame;
  car.velocityBearing = out.angle;
  car.largePush = out.large ? 1u : 0u;
  car.pull = out.result;
}

}  // namespace kamata::sim
