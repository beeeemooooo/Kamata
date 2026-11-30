#pragma once
// Three functions that turn directions into angles and rotation matrices with the game's own arctangent (a table) and rotations:
// 0x20ABC0 (the view matrix of a camera at a position looking along a direction), 0x207438 (the angles that aim one direction and
// the angle of a second direction as seen from there) and 0x203398 (the attitude of a car from the points of its four wheels). The
// roles are assumed from the arithmetic. Pure functions of values; `table` is the callable `float(std::int32_t)` that reads the
// game's table (core/atan_table.h); where the values live is in tests/v1/thunks/thunk_20abc0.cpp, thunk_207438.cpp, thunk_203398.cpp
// and docs/behaviour/fields-car.md. The square root is the instruction sqrt.s without the compiler's fallback for a NaN
// (behaviour/arithmetic.md 6.10).
#include <array>

#include "core/atan_table.h"
#include "core/rotation.h"
#include "core/vec4.h"

namespace kamata::sim {

struct LookAt {
  float horizontal;  // the length of the direction's x and z, which the original stores in the direction's w
  core::Mat4 matrix;
};

// 0x20ABC0: translate the identity by minus the position (its w set to 1), turn it about y by minus the angle of the direction
// about y, then about x by its angle above the horizontal.
template <class Table>
LookAt lookAtMatrix(const core::Vec4& direction, const core::Vec4& position, Table table) {
  LookAt out{};
  const float yaw = -core::atan2FromTable(direction.x, direction.z, table);
  out.horizontal = core::squareRootInstruction(direction.x * direction.x + direction.z * direction.z);
  const float pitch = core::atan2FromTable(direction.y, out.horizontal, table);
  core::Vec4 away = core::scale(position, -1.0f);
  away.w = 1.0f;
  out.matrix = core::rotateRows(core::rotationX(pitch), core::rotateRows(core::rotationY(yaw), core::translated(core::identity(), away)));
  return out;
}

// The angle of a unit direction above the horizontal (the arctangent of its y over the horizontal length, which is the root of one
// minus y squared) and its yaw about y (minus x over z), as the game's arctangent gives them. The square root is the instruction
// sqrt.s without the compiler's fallback for a NaN (behaviour/arithmetic.md 6.10).
struct DirectionAngles {
  float pitch, yaw;
};

template <class Table>
DirectionAngles directionAngles(const core::Vec4& unit, Table table) {
  return {core::atan2FromTable(unit.y, core::squareRootInstruction(1.0f - unit.y * unit.y), table),
          core::atan2FromTable(-unit.x, unit.z, table)};
}

struct AimAngles {
  core::Vec4 first, second;  // the two directions, normalised
  float pitch, yaw, roll;
};

// 0x207438.
template <class Table>
AimAngles aimAngles(const core::Vec4& first, const core::Vec4& second, Table table) {
  AimAngles out{};
  out.first = core::normalize(first);
  out.second = core::normalize(second);
  const DirectionAngles angles = directionAngles(out.first, table);
  const float pitch = angles.pitch;
  const float yaw = angles.yaw;
  const core::Vec4 seen = core::transform(core::yawPitchTurn(pitch, yaw), out.second);  // the second direction through the turn by yaw then pitch
  const float roll = -core::atan2FromTable(seen.x, -seen.y, table);
  out.pitch = pitch;
  out.yaw = yaw;
  out.roll = roll;
  return out;
}

struct CarAttitudeInputs {
  std::array<core::Vec4, 4> wheelPoints;  // the four wheels' points, summed in order
  core::Mat4 frame;                       // the car's frame, which carries the sum into the car's own axes
  core::Vec4 firstAxis, secondAxis;       // two directions that the attitude turns
};

struct CarAttitude {
  core::Vec4 up;           // the normalised sum of the wheel points (assumed the car's up axis)
  float pitch;
  float angleAboutZ;  // the angle that turns the matrices about z (their second rotation); not the yaw of the other two kernels
  core::Mat4 toCar, fromCar;
  core::Vec4 turnedFirst, turnedSecond;
};

// 0x203398.
template <class Table>
CarAttitude carAttitude(const CarAttitudeInputs& in, Table table) {
  CarAttitude out{};
  core::Vec4 sum{};
  for (const core::Vec4& point : in.wheelPoints) sum = core::add(sum, point);
  out.up = core::normalize(sum);
  const core::Vec4 carUp = core::transform(in.frame, out.up);  // `up` through the frame
  out.pitch = -core::atan2FromTable(carUp.z, -carUp.y, table);
  const float horizontal = core::squareRootInstruction(carUp.y * carUp.y + carUp.z * carUp.z);
  out.angleAboutZ = core::atan2FromTable(carUp.x, horizontal, table);
  const core::XZFrames frames = core::xzFrames(out.pitch, out.angleAboutZ);
  out.toCar = frames.to;
  out.fromCar = frames.from;
  out.turnedFirst = core::transform(out.toCar, in.firstAxis);
  out.turnedSecond = core::transform(out.toCar, in.secondAxis);
  return out;
}

}  // namespace kamata::sim
