#pragma once
// 0x204A80: a push on a car, from a slip value: its size is folded into a range (the value less
// a limit from the other side when it is over a first limit), then, under a second limit, scaled up from the value over the limit by the car's
// factor and constants (flag 0), or over it, the factor times two constants (flag 1); a slow car pushes less. The push goes along the
// car's direction, turned about y by minus the arctangent of its x and z, and through the car's matrix. Ported from the instruction
// order; the roles are assumed. Pure function of values; where the values live is in tests/v1/thunks/thunk_204a80.cpp and
// docs/behaviour/fields-car.md. `table` is the callable `float(std::int32_t)` that reads the game's arctangent table.
#include "core/atan_table.h"
#include "core/rotation.h"
#include "core/vec4.h"
#include "sim/constants/push.h"
#include "sim/push_stage.h"

namespace kamata::sim {

struct LateralPushInputs {
  float slip;
  float factor;
  float speed;
  float directionX, directionZ;
  core::Mat4 frame;           // the car's matrix
  LateralPushConstants constants;
};


// What the push gives. The words the original also leaves in its work record (the folded slip, the size of the push, the matrix and the vector it is made
// with) are read by nothing (behaviour/scratch-census.md); the kernel keeps them as locals.
struct LateralPush {
  bool large;                 // the push is the large one
  float angle;                // minus the arctangent
  core::Vec4 result;          // the push through the turn and the car's matrix
};

template <class Table>
LateralPush lateralPush(const LateralPushInputs& in, Table table) {
  const LateralPushConstants& k = in.constants;
  LateralPush out{};
  float slip = in.slip;
  if (slip < 0.0f) slip = -slip;
  if (slip < 0.0f) slip = -slip;  // the listing tests the result again (never true for a number)
  float folded = foldAbove(slip, k.foldAt, k.foldFrom);  // the slip's size folded
  float push;
  if (folded < k.smallBelow) {
    out.large = false;
    folded = folded / k.smallBelow;
    push = ((in.factor * k.smallScale) * folded) * k.smallExtra;
  } else {
    out.large = true;
    push = (in.factor * k.largeScale) * k.largeExtra;
  }
  push = slowedPush(push, in.speed, k.slowScale);
  out.angle = -core::atan2FromTable(in.directionX, in.directionZ, table);
  out.result = core::transform(in.frame, core::transform(core::turnedAboutY(out.angle), {0.0f, 0.0f, -push, 0.0f}));
  return out;
}

}  // namespace kamata::sim
