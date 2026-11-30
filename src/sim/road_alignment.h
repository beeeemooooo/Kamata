#pragma once
// 0x203A80: how a car lies on the road under it, once a tick. Its heading is the arctangent of two numbers the car keeps; the direction
// it travels is that of its velocity in the car's own frame; both the travel and the car's angle (moved by an offset and brought back by
// one turn) are compared with the road's angle at the car's node, and a flag says whether each is within a limit of it. The roles are
// assumed. Pure function of values; where the values live is in tests/v1/thunks/thunk_203a80.cpp and docs/behaviour/fields-car.md.
// `table` is the callable `float(std::int32_t)` that reads the game's arctangent table.
#include "core/angle.h"
#include "core/atan_table.h"
#include "core/vec4.h"
#include "sim/wrap_bounds.h"

namespace kamata::sim {

struct RoadAlignmentConstants {
  float movingLimit;       // the travel is along the road when it is within this of the road's angle
  float angleOffset;       // added to the car's angle before it is compared
  WrapBounds angleWrap;    // and brought back by one turn
  float facingLimit;       // the car faces along the road when its angle is within this of the road's
};

struct RoadAlignmentInputs {
  float directionFirst, directionSecond;  // the two numbers the heading is the arctangent of
  core::Vec4 velocity;
  core::Mat4 toFrame;                     // turns the velocity into the car's frame
  float roadAngle;
  float carAngle;
  RoadAlignmentConstants constants;
};

struct RoadAlignment {
  float heading;
  float travel;            // the angle of the velocity in the car's frame (x and z)
  bool movingAlong;
  bool facingAlong;
};

template <class Table>
RoadAlignment roadAlignment(const RoadAlignmentInputs& in, Table table) {
  const RoadAlignmentConstants& k = in.constants;
  RoadAlignment out{};
  out.heading = core::atan2FromTable(in.directionFirst, in.directionSecond, table);
  const core::Vec4 inFrame = core::transform(in.toFrame, in.velocity);
  out.travel = core::atan2FromTable(inFrame.z, inFrame.x, table);
  out.movingAlong = core::sizeByNegation(core::angleDifference(out.travel, in.roadAngle)) < k.movingLimit;
  const float facing = wrapBy(in.carAngle + k.angleOffset, k.angleWrap);
  out.facingAlong = core::sizeByNegation(core::angleDifference(facing, in.roadAngle)) < k.facingLimit;
  return out;
}

}  // namespace kamata::sim
