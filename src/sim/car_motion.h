#pragma once
// 0x203560: the arithmetic of the step of a car's body (assumed roles): the change of its angles for the tick is the angular rate times the
// time step, with a bias added to its second lane and each lane pulled back towards a range; the change of its position is the velocity
// times the time step; both are rounded to steps of a thousandth (assumed: the game's way of keeping a float sum repeatable: times 1000,
// cut to an integer, back, times a factor). Below the second game mode the car does not move along the ground. The angles are held in a
// range, the frames of the car are built from them, and the speeds come from the velocity. The calls of the other functions are in
// tests/v1/thunks/thunk_203560.cpp, where the values live too (docs/behaviour/fields-car.md). Pure functions of values. The square roots
// are the instruction sqrt.s without the compiler's fallback for a NaN (behaviour/arithmetic.md 6.10).
#include <array>
#include <cstdint>

#include "core/rotation.h"
#include "core/vec4.h"

namespace kamata::sim {

// A value above `high` loses `highStep`, one below `low` gains `lowStep`.
struct PullRange {
  float high, highStep, low, lowStep;
};

inline float pulledIntoRange(float value, const PullRange& range) {
  if (range.high < value) return value - range.highStep;
  if (value < range.low) return value + range.lowStep;
  return value;
}

// The scaled angular rate: its second lane takes the bias first, then every one of the three lanes is pulled by its range (the w lane is
// left as it is).
inline core::Vec4 pulledChange(const core::Vec4& scaledRate, float bias, const std::array<PullRange, 3>& ranges) {
  return {pulledIntoRange(scaledRate.x, ranges[0]), pulledIntoRange(scaledRate.y + bias, ranges[1]), pulledIntoRange(scaledRate.z, ranges[2]), scaledRate.w};
}

// A vector rounded to steps of a thousandth: times 1000, cut to integers (the original leaves them in its work record, where nothing reads
// them), turned back to floats, times `factor`.
inline constexpr float kRoundingSteps = 1000.0f;

inline core::Vec4 quantized(const core::Vec4& v, float factor) {
  const std::array<std::int32_t, 4> integers = core::toIntegers(core::scale(v, kRoundingSteps));
  return core::scale(core::fromIntegers(integers[0], integers[1], integers[2], integers[3]), factor);
}

// The angles held in a range, the high end first.
inline float heldInRange(float value, float low, float high) {
  if (high < value) value = high;
  if (value < low) value = low;
  return value;
}

// From the second game mode on the car moves by the whole change; below it only its height moves and its horizontal velocity is zero.
inline constexpr std::int32_t kMovesOnGroundFromMode = 2;

struct BodyMove {
  core::Vec4 position;
  float velocityX, velocityZ;
};

inline BodyMove movedBody(std::int32_t mode, const core::Vec4& position, float velocityX, float velocityZ, const core::Vec4& change) {
  if (mode < kMovesOnGroundFromMode) {
    core::Vec4 held = position;
    held.y = position.y + change.y;
    return {held, 0.0f, 0.0f};
  }
  return {core::add(position, change), velocityX, velocityZ};
}

// The two frames of the car's angles (assumed roles; which way each carries a point is not established): the rotations by minus the angles
// with the position added to the last row, and the rotations by the angles themselves, in the opposite order, with no position.
struct BodyFrames {
  core::Mat4 withPosition, rotationOnly;
};

inline BodyFrames bodyFrames(const core::Vec4& angles, const core::Vec4& position) {
  return {core::translated(core::frameOfAngles(angles), position), core::inverseFrameOfAngles(angles)};
}

// The vector the original calls up (it is carried through the second frame) and the forward vector it makes from it: times a scale.
struct BodyUp {
  core::Vec4 up, forward;
};

inline BodyUp bodyUp(const core::Mat4& rotationOnly, const core::Vec4& reference, float forwardScale) {
  const core::Vec4 up = core::transform(rotationOnly, reference);
  return {up, core::scale(up, forwardScale)};
}

// The speeds from the velocity: in all (from the speed along the ground, which the original leaves in its work record), the last in the units the
// original shows (times 3600 over 1000), and two ratios to the divisor of the original's tuning words: the speed in all and a value of the car's.
struct BodySpeeds {
  float total, perHour, totalRatio, carValueRatio;
};

inline constexpr float kSecondsPerHour = 3600.0f, kMetresPerKilometre = 1000.0f;

inline BodySpeeds bodySpeeds(float velocityX, float velocityY, float velocityZ, float carValue, float divisor) {
  const float ground = core::horizontalLength(velocityX, velocityZ);
  const float total = core::squareRootInstruction(ground * ground + velocityY * velocityY);
  return {total, (total * kSecondsPerHour) / kMetresPerKilometre, total / divisor, carValue / divisor};
}

}  // namespace kamata::sim
