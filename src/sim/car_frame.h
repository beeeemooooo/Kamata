#pragma once
// 0x2020B8 (without the wheels' contact flags, which are in wheel.h): the frames of a car from the slope under it, once a tick. The
// slope is three numbers the car keeps (a height and two horizontal ones): its bearing is the arctangent of the horizontal two and its
// incline that of the height over their length. Two matrices turn the car's frame into the slope's and back. A wheel that sinks under
// the ground lifts the car by the deepest of them along an up vector, and the car's own velocity (assumed) loses what it has
// across the slope. The roles are assumed. Pure functions of values; where the values live is in tests/v1/thunks/thunk_2020b8.cpp and
// docs/behaviour/fields-car.md. The angle of the car must be small enough for the game's own rotations (they loop for a huge one).
// `table` is the callable `float(std::int32_t)` that reads the game's arctangent table.
#include <array>
#include <cstdint>
#include <optional>

#include "core/atan_table.h"
#include "core/rotation.h"
#include "core/vec4.h"
#include "sim/wheel.h"

namespace kamata::sim {

struct SlopeAngles {
  float bearing, incline;
};

struct Slope {
  SlopeAngles angles;
  float length;  // of the two horizontal numbers
};

// `height` and the two horizontal numbers `across` and `along` of the slope, as the car keeps them.
template <class Table>
Slope slopeOf(float height, float across, float along, Table table) {
  const float length = core::squareRootInstruction(across * across + along * along);
  return {{-core::atan2FromTable(along, -across, table), core::atan2FromTable(height, length, table)}, length};
}

template <class Table>
SlopeAngles slopeAngles(float height, float across, float along, Table table) {
  return slopeOf(height, across, along, table).angles;
}

// The frame that turns the car's into the slope's (`to`) and back (`from`).
inline core::XZFrames slopeFrames(const SlopeAngles& angles) { return core::xzFrames(angles.bearing, angles.incline); }

// How far under the ground the deepest wheel is (0 when none is): each wheel's height is added to what has been found and, when that is
// below zero, the difference is taken off it, which is the original's arithmetic and not quite the negated height.
inline float deepestSinking(const std::array<float, kWheelCount>& wheelHeights) {
  float sunk = 0.0f;
  for (const float height : wheelHeights) {
    const float lowered = height + sunk;
    if (lowered < 0.0f) sunk = sunk - lowered;
  }
  return sunk;
}

struct LiftInputs {
  SlopeAngles angles;
  core::Mat4 toSlope;                           // slopeFrames(angles).to
  float carAngle;                               // about y
  std::array<float, kWheelCount> wheelHeights;
  core::Vec4 up, position, velocity;
};

struct LiftedCar {
  core::Vec4 position, velocity;
};

// When a wheel is under the ground: the car lifted by the deepest sinking along `up`, and its velocity turned into the slope's frame (the
// car's own angle about y after the slope's frame), stripped of its y there, and turned back. Nothing when no wheel is under it.
inline std::optional<LiftedCar> liftCar(const LiftInputs& in) {
  const float sunk = deepestSinking(in.wheelHeights);
  if (!(0.0f < sunk)) return std::nullopt;
  const core::Mat4 into = core::rotateRows(core::rotationY(in.carAngle), in.toSlope);
  const core::Mat4 back = core::rotateRows(
      core::rotationX(in.angles.bearing), core::rotateRows(core::rotationZ(in.angles.incline), core::turnedAboutY(-in.carAngle)));
  core::Vec4 inSlope = core::transform(into, in.velocity);
  inSlope.y = 0.0f;
  return LiftedCar{core::add(in.position, core::scale(in.up, sunk)), core::transform(back, inSlope)};
}

}  // namespace kamata::sim
