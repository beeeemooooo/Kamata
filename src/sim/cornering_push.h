#pragma once
// 0x2023E0: a push on a car across its direction, like lateralPush (0x204A80) but from the car's own velocity: the velocity is turned
// into the car's frame, its bearing there (the arctangent of its x and z) is folded into a range, and from it and the car's factor and
// a tuning record a push is made: scaled up from the bearing under a limit, a flat one over it, negated for a bearing of one sign and
// made smaller for a slow car (the stages in push_stage.h). The push goes along the car's x, turned about y by that bearing; its sideways
// part is held under two limits (the second softening what is over it by the square of a cosine) and the vector is turned back and
// through the car's matrix. Ported from the instruction order; the roles are assumed. Pure function of values; where the values live is
// in tests/v1/thunks/thunk_2023e0.cpp and docs/behaviour/fields-car.md. `table` is the callable `float(std::int32_t)` that reads the
// game's arctangent table.
#include "core/atan_table.h"
#include "core/rotation.h"
#include "core/trig.h"
#include "core/vec4.h"
#include "sim/constants/push.h"
#include "sim/push_stage.h"

namespace kamata::sim {

inline constexpr float kHalfTurnDegrees = 180.0f;  // an immediate of the instructions

struct CorneringInputs {
  core::Vec4 velocity;
  core::Mat4 toFrame;         // turns the velocity into the car's frame
  core::Mat4 frame;           // the car's matrix, which the result goes through
  float factor, speed;
  float limitTune, pushTune, slideTune;  // the three numbers of the tuning record
  CorneringConstants constants;
};

// What the push gives. The words the original also leaves in its work record (the folded bearing, the push and its vector, the sideways part, the
// softened excess, the turn) are read by nothing (behaviour/scratch-census.md); the kernel keeps them as locals.
struct CorneringPush {
  core::Vec4 inFrame;         // the velocity in the car's frame
  float angle;                // minus the bearing
  bool large;                 // the flat push
  core::Vec4 result;          // the push turned and held, through the car's matrix
};

template <class Table>
CorneringPush corneringPush(const CorneringInputs& in, Table table) {
  const CorneringConstants& k = in.constants;
  CorneringPush out{};
  out.inFrame = core::transform(in.toFrame, in.velocity);
  const float bearing = core::atan2FromTable(out.inFrame.x, out.inFrame.z, table);
  out.angle = -bearing;
  const float folded = foldAbove((-bearing < 0.0f) ? bearing : -bearing, k.foldAt, k.foldFrom);
  const float limit = (in.limitTune * k.tuneScale) / kHalfTurnDegrees;
  float push;
  if (folded < limit) {
    push = ((in.factor * k.smallScale) * (folded / limit)) * in.pushTune;
  } else {
    out.large = true;
    push = (in.factor * k.largeScale) * in.pushTune;
  }
  if (out.angle < 0.0f) push = -push;
  push = slowedPush(push, in.speed, k.slowScale);
  core::Vec4 vector = core::transform(core::turnedAboutY(out.angle), {push, 0.0f, 0.0f, 0.0f});
  float slide = vector.z < 0.0f ? -vector.z : vector.z;  // the sideways part, held under its limits
  const float firstLimit = in.factor * k.slideScale;
  if (firstLimit < slide) slide = firstLimit;
  const float secondLimit = firstLimit * in.slideTune;
  if (secondLimit < slide) {
    const float cosine = core::gameCos(folded + folded);  // what is over the second limit is softened by the square of the cosine of twice the folded bearing
    slide = ((slide - secondLimit) * (cosine * cosine)) + secondLimit;
    vector.z = vector.z > 0.0f ? slide : -slide;
  }
  out.result = core::transform(in.frame, core::transform(core::turnedAboutY(-out.angle), vector));
  return out;
}

}  // namespace kamata::sim
