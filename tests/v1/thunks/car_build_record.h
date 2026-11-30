#pragma once
// A car being built, in guest memory (docs/behaviour/setup-and-seed.md 6.1; sim/car_build.h, sim/car_physics.h): the specification and model records
// through their maps, the constants of the data section from the global pointer, the words of the car that the stages return but the update tree does
// not read (stored here, by their offsets, so that memory stays the original's), and the refs to the parts of a specification. Shared by the thunks of
// 0x219538, 0x219588, 0x2199E0, 0x219BA0 and 0x219BA8.
#include <cstdint>

#include "car_body_map.h"
#include "car_map.h"
#include "car_model_map.h"
#include "car_spec_map.h"
#include "global_words_map.h"
#include "handling_map.h"
#include "record_io.h"
#include "spec_layout.h"
#include "sim/car_body.h"
#include "sim/car_build.h"
#include "sim/car_physics.h"
#include "thunk.h"
#include "world_globals.h"

namespace kamata::v1::car_build {

// The game's floats of the geometry (gp - 0x799C .. - 0x7994) and of the physics (gp - 0x7990 .. - 0x797C).
inline sim::CarBuildConstants buildConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - 0x799C), call.readFloat(gp - 0x7998), call.readFloat(gp - 0x7994)};
}
inline sim::CarPhysicsConstants physicsConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - 0x798C), call.readFloat(gp - 0x7990), call.readFloat(gp - 0x7988),
          call.readFloat(gp - 0x7984), call.readFloat(gp - 0x7980), call.readFloat(gp - 0x797C)};
}

// The geometry of the car at `car` from the model block at `modelAddress`, for the car number `index` (sim::buildCarGeometry), stored through the car's
// maps (the words the tree does not read are not stored: V0 masks them). 0x219538 clears the car first and then does this; 0x219588 is this alone.
inline void buildGeometryOnGuest(Call& call, std::uint32_t car, std::uint32_t index, std::uint32_t modelAddress) {
  const sim::CarModel model = readRecord<sim::CarModel>(call, modelAddress, kCarModelMap);
  const sim::BuiltCar built = sim::buildCarGeometry(model, buildConstants(call), static_cast<std::int32_t>(index));
  const sim::Car before = readRecord<sim::Car>(call, car, kCarMap);
  sim::Car after = before;
  sim::applyBuiltCar(after, built);
  writeChanges(call, car, before, after, kCarMap);
  const sim::CarBody bodyBefore = readRecord<sim::CarBody>(call, car, kCarBodyMap);  // the geometry's words that are the car's body (simstate.md 7.14)
  sim::CarBody bodyAfter = bodyBefore;
  sim::applyBuiltBody(bodyAfter, built);
  writeChanges(call, car, bodyBefore, bodyAfter, kCarBodyMap);
}

}  // namespace kamata::v1::car_build
