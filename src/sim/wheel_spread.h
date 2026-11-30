#pragma once
// 0x207F38: a direction the car keeps (assumed: the push it gives, a vector at +0x190) is spread over the four wheels, once a tick. The
// direction's three numbers give a frame (a bearing and an incline; not the slope of 0x2020B8: the bearing here is not turned over); the four
// wheel vectors turned by it give, by the sums of their z lanes in two pairs and of their x lanes in two other pairs, shares of the whole;
// a pair with no wheel on the ground gives its share to the other, and a pair's share goes to its two wheels, all to the one that touches
// or by the sums of x. Each wheel's share of the direction, times minus the car's factor, is turned by the wheel's frame, kept to its y, and
// turned back by the frame's inverse; the wheel keeps the result when it touches the ground. The roles are assumed. Pure functions of
// values; where the values live is in tests/v1/thunks/thunk_207f38.cpp and docs/behaviour/fields-car.md. `table` is the callable
// `float(std::int32_t)` that reads the game's arctangent table.
#include <array>
#include <cstdint>

#include "core/atan_table.h"
#include "core/rotation.h"
#include "core/vec4.h"
#include "sim/wheel.h"

namespace kamata::sim {

struct SpreadSlope {
  float bearing, incline, length;
};

// The direction's first number is the height, the others the horizontal pair. Not `slopeOf` (car_frame.h): the bearing here is the arctangent
// of along over across, not of along over minus across, and the incline is negated; the frame is the turn about x and then z, not xzFrames.
template <class Table>
SpreadSlope spreadSlope(float height, float across, float along, Table table) {
  const float length = core::squareRootInstruction(across * across + along * along);
  return {-core::atan2FromTable(along, across, table), -core::atan2FromTable(height, length, table), length};
}

inline core::Mat4 spreadFrame(const SpreadSlope& slope) {
  return core::rotateRows(core::rotationZ(slope.incline), core::rotateRows(core::rotationX(slope.bearing), core::identity()));
}

// The sizes of two sums and their shares of the total.
struct PairShares {
  float first, second;
  float firstShare, secondShare;
};

inline PairShares pairShares(float firstSum, float secondSum) {
  const float first = core::sizeByNegation(firstSum), second = core::sizeByNegation(secondSum);
  const float total = first + second;
  return {first, second, first / total, second / total};
}

// A pair of wheels gives its share up when no wheel of it touches the ground, to the other pair; the front pair is looked at first and the
// rear pair only when the front has a wheel in contact (so with no wheel touching at all the front pair's answer stays).
inline void shareToTouchingPair(std::array<float, 2>& pairShare, const std::array<bool, kWheelCount>& touching) {
  if (!touching[0] && !touching[1]) {
    pairShare[0] = 0.0f;
    pairShare[1] = 1.0f;
  } else if (!touching[2] && !touching[3]) {
    pairShare[1] = 0.0f;
    pairShare[0] = 1.0f;
  }
}

// A pair's share goes to the wheel that touches, or by the shares of the sides when both do.
inline std::array<float, 2> shareWithinPair(float share, bool firstTouches, bool secondTouches, float sideFirst, float sideSecond) {
  if (!firstTouches) return {0.0f, share};
  if (!secondTouches) return {share, 0.0f};
  return {share * sideFirst, share * sideSecond};
}

struct SpreadInputs {
  core::Vec4 direction;
  std::array<core::Vec4, kWheelCount> wheelVectors;
  std::array<bool, kWheelCount> touching;
  std::array<core::Mat4, kWheelCount> frameTo, frameFrom;
  float factor;
};

struct WheelForce {
  core::Vec4 force;     // the direction times minus the factor times the wheel's share
  core::Vec4 settled;   // through the wheel's frame (its x and z zero) and the frame's inverse
  core::Vec4 kept;      // settled when the wheel touches, else zero
};

// The words the original also leaves in its work record (the frame, the sums and shares of the pairs, the share of each wheel, the force in the wheel's own
// frame) are read by nothing (behaviour/scratch-census.md); the kernel keeps them as locals.
struct WheelSpread {
  SpreadSlope slope;
  std::array<core::Vec4, kWheelCount> turned;
  std::array<WheelForce, kWheelCount> forces;
};

template <class Table>
WheelSpread spreadOverWheels(const SpreadInputs& in, Table table) {
  WheelSpread out{};
  out.slope = spreadSlope(in.direction.x, in.direction.y, in.direction.z, table);
  const core::Mat4 frame = spreadFrame(out.slope);
  for (std::size_t wheel = 0; wheel < out.turned.size(); ++wheel) out.turned[wheel] = core::transform(frame, in.wheelVectors[wheel]);
  const PairShares lengthwise = pairShares(out.turned[0].z + out.turned[1].z, out.turned[2].z + out.turned[3].z);  // the z sums of wheels (0, 1) and (2, 3)
  const PairShares sideways = pairShares(out.turned[0].x + out.turned[2].x, out.turned[1].x + out.turned[3].x);    // the x sums of (0, 2) and (1, 3)
  std::array<float, 2> pairShare = {lengthwise.secondShare, lengthwise.firstShare};  // the share of wheels (0, 1) and of (2, 3), after the contacts
  shareToTouchingPair(pairShare, in.touching);
  const std::array<float, 2> front = shareWithinPair(pairShare[0], in.touching[0], in.touching[1], sideways.secondShare, sideways.firstShare);
  const std::array<float, 2> rear = shareWithinPair(pairShare[1], in.touching[2], in.touching[3], sideways.secondShare, sideways.firstShare);
  const std::array<float, kWheelCount> wheelShare = {front[0], front[1], rear[0], rear[1]};
  for (std::size_t wheel = 0; wheel < out.forces.size(); ++wheel) {
    WheelForce& f = out.forces[wheel];
    f.force = core::scale(in.direction, -in.factor * wheelShare[wheel]);
    core::Vec4 local = core::transform(in.frameTo[wheel], f.force);  // through the wheel's frame, with its x and z zero
    local.x = 0.0f;
    local.z = 0.0f;
    f.settled = core::transform(in.frameFrom[wheel], local);
    f.kept = in.touching[wheel] ? f.settled : core::Vec4{0.0f, 0.0f, 0.0f, 0.0f};
  }
  return out;
}

}  // namespace kamata::sim
