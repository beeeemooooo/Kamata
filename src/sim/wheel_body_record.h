#pragma once
// The body of a wheel (docs/behaviour/fields-wheel.md, simstate.md 7.14, register row D18): the constants of a wheel's suspension and its lift, which the car's
// set-up writes once from the car's model and specification and which nothing in a race writes (`v1_free_run --constancy` over both whole races). They are
// `SimData`'s, in `CarBody::wheels`; the wheel's state half is `sim::Wheel` (wheel_record.h). Where each member sits in the game's wheel record is the field
// map in tests/v1/thunks/wheel_body_map.h (the loader and the thunks know it; `src` does not). Plain values, copied with `=`.
#include <array>

#include "core/vec4.h"
#include "sim/wheel.h"

namespace kamata::sim {

struct WheelBody {
  float lift;               // added to the anchor's y for a wheel particle and for the point the course is looked up at; the lowered model's is reduced by the creation
  core::Vec4 mount;         // the point the wheel hangs from
  float travelMax;          // the model's travel plus the specification's wheel size: the spring acts on (travelMax - travel)
  float springRate;         // the car's weight on the wheel pair, over the wheel size
  float damperRising, damperFalling;  // the specification's damping, chosen by the sign of the travel rate
  float leverRatio;         // times the spring force gives the travel force
};

using WheelBodies = std::array<WheelBody, kWheelCount>;

static_assert(sizeof(WheelBody) == 40, "the record is its fields and nothing else: no padding, so a comparison by bytes is a comparison of the fields");

}  // namespace kamata::sim
