#pragma once
// 0x208308: a wheel's record is placed on the course. Its mount (a point of the wheel), turned through the car's matrix and raised by the
// wheel's lift, is the point to look the segment up for (0x20AD90, which the thunk calls); and the position the course gives back, seen in
// the car's frame, gives the wheel the pair of frames of a slope (as 0x2020B8 makes them: car_frame.h). The roles are assumed. Pure
// functions of values; where the values live is in tests/v1/thunks/thunk_208308.cpp and docs/behaviour/fields-car.md and fields-wheel.md.
// `table` is the callable `float(std::int32_t)` that reads the game's arctangent table.
#include "core/rotation.h"
#include "core/vec4.h"
#include "sim/car_frame.h"

namespace kamata::sim {

// The point to look the segment up for: the mount through the car's matrix, its y raised by `lift`.
inline core::Vec4 wheelLookupPoint(const core::Mat4& carMatrix, const core::Vec4& mount, float lift) {
  core::Vec4 point = core::transform(carMatrix, mount);
  point.y = point.y + lift;
  return point;
}

struct WheelOnCourse {
  Slope slope;             // of the course's position seen in the car's frame: its height is the local x, its two horizontal numbers the local y and z
  core::XZFrames frames;
};

template <class Table>
WheelOnCourse wheelOnCourse(const core::Mat4& toFrame, const core::Vec4& position, Table table) {
  WheelOnCourse out{};
  const core::Vec4 local = core::transform(toFrame, position);
  out.slope = slopeOf(local.x, local.y, local.z, table);
  out.frames = slopeFrames(out.slope.angles);
  return out;
}

}  // namespace kamata::sim
