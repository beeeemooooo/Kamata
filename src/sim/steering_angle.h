#pragma once
// 0x2078C8, two parts of one function: the spin of the car's four wheels (two steps from the car, chosen by its mode, with a dead zone
// and folded back around a whole number of units, added to the four wheel angles), and the steering angle, which follows a target
// made from the lateral value and the steering value by a small step computed in double precision (stored also as a signed
// reference, -127 to 127 as a fraction of the full-scale angle when the target is within it). Ported from the instruction order; the
// game's angle constants (pi, 2 pi, -pi, checked in the snapshot) are core::wrapOnce. The roles are assumed from the arithmetic (the
// steps look like wheel spin: the first step like the car's driven speed); the names say what each value does in it. Pure functions
// of values; where the values live is in tests/v1/thunks/thunk_2078c8.cpp and docs/behaviour/fields-car.md and fields-wheel.md.
#include <array>
#include <cstdint>

#include "core/angle.h"
#include "core/convert.h"
#include "core/double_math.h"
#include "sim/wheel.h"

namespace kamata::sim {

using WheelAngles = std::array<float, kWheelCount>;

struct WheelSpinConstants {
  float deadNegativeFirst, deadPositiveFirst, deadNegativeSecond, deadPositiveSecond;  // a step below these counts as zero
};

inline constexpr std::int32_t kSplitMode = 2;  // the first step goes to the second pair of wheels
inline constexpr std::int32_t kBothMode = 3;   // one step goes to both pairs

struct WheelSpinInputs {
  std::int32_t mode;
  float engagement;      // above zero, the car steps by its second step (reversed when `reverse` is below zero)
  float reverse;
  float firstStep, secondStep;  // the car's two step values, per second
  float dt;
  float unit;            // the class's table value: a step is folded around whole units of it
  WheelSpinConstants constants;
};

struct SteeringAngleConstants {
  float speedFloor;      // below this speed the lateral value does not count
  float maxTarget;       // the target is at most this...
  float minTarget;       // ...and below this the target is followed by the small-target rule
  float fullScaleAngle;  // the angle over this, times 127, is the reference
};

struct SteeringAngleInputs {
  float speed;
  float lateral;
  float steeringValue;   // steering.h's value
  float angle;           // the steering angle so far
  float dt;
  SteeringAngleConstants constants;
};

struct SteeringAngleResult {
  float angle;
  std::int32_t reference;
  float wrapped;         // the angle wrapped once, stored in two places
};

namespace steering_angle_detail {
constexpr float kHalf = 0.5f;
constexpr float kSteerScale = 15.0f;
constexpr double kSmallTargetTime = 0.2;  // the double constant 0x3FC999999999999A: the small-target rule divides the turn by it
constexpr float kReferenceScale = 127.0f;

inline float deadZone(float step, float negativeBelow, float positiveBelow) {
  if (step < 0.0f) return -step < negativeBelow ? 0.0f : step;
  return step < positiveBelow ? 0.0f : step;
}

// The step reduced by whole units of `unit` and mirrored: a step beyond one unit comes back as its distance from the nearest
// multiple, so fold(9, 8) is 5 and fold(-9, 8) is -5; a step within one unit is unchanged.
inline float fold(float step, float unit) {
  const std::int32_t turns = core::softFloatToInt32(step / unit);
  if (0.0f <= step) {
    if (!(unit < step)) return step;
    float rest = (step - unit * static_cast<float>(turns)) - unit * kHalf;
    if (rest < 0.0f) rest = -rest;
    return unit - rest;
  }
  if (!(step < -unit)) return step;
  float rest = (step - unit * static_cast<float>(turns)) + unit * kHalf;
  if (rest < 0.0f) rest = -rest;
  return rest + (-unit);
}
}  // namespace steering_angle_detail

// The first two angles turn by the first result, the last two by the second.
inline WheelAngles spinWheels(const WheelSpinInputs& in, WheelAngles angles) {
  using namespace steering_angle_detail;
  const WheelSpinConstants& k = in.constants;
  const float first = in.firstStep * in.dt;
  const float second = in.secondStep * in.dt;
  const float driven = 0.0f < in.engagement ? (in.reverse < 0.0f ? -second : second) : first;
  float toFirstPair, toSecondPair;
  if (in.mode == kSplitMode) {
    toFirstPair = driven;
    toSecondPair = first;
  } else if (in.mode == kBothMode) {
    toFirstPair = driven;
    toSecondPair = driven;
  } else {
    toFirstPair = first;
    toSecondPair = driven;
  }
  toFirstPair = fold(deadZone(toFirstPair, k.deadNegativeFirst, k.deadPositiveFirst), in.unit);
  toSecondPair = fold(deadZone(toSecondPair, k.deadNegativeSecond, k.deadPositiveSecond), in.unit);
  angles[0] = core::wrapOnce(angles[0] + toFirstPair);
  angles[1] = core::wrapOnce(angles[1] + toFirstPair);
  angles[2] = core::wrapOnce(angles[2] + toSecondPair);
  angles[3] = core::wrapOnce(angles[3] + toSecondPair);
  return angles;
}

inline SteeringAngleResult moveSteeringAngle(const SteeringAngleInputs& in) {
  using namespace steering_angle_detail;
  const SteeringAngleConstants& k = in.constants;
  float target = in.lateral < 0.0f ? -in.lateral : in.lateral;
  if (in.speed < k.speedFloor) target = 0.0f;
  const float pull = (in.steeringValue < 0.0f ? -in.steeringValue : in.steeringValue) * kSteerScale;
  if (target < pull) target = pull;
  if (k.maxTarget < target) target = k.maxTarget;
  const bool smallTarget = target < k.minTarget;
  if (in.steeringValue < 0.0f) target = -target;
  const float turn = core::angleDifference(target, in.angle);
  const double start = core::widen(in.angle);
  // 0x2D2DD0 widen, 0x2D1550 divide, 0x2D1298 multiply, 0x2D11D8 add, 0x2D1A70 narrow: the soft-float library, here the operators
  const double wide = core::widen(turn);
  const double step = smallTarget ? (wide / kSmallTargetTime) * core::widen(in.dt) : (wide + wide) * core::widen(in.dt);
  SteeringAngleResult out{};
  out.angle = core::narrow(start + step);
  out.reference = core::softFloatToInt32((out.angle / k.fullScaleAngle) * kReferenceScale);
  out.wrapped = core::wrapOnce(out.angle);
  return out;
}

}  // namespace kamata::sim
