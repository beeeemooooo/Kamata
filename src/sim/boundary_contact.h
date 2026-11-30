#pragma once
// 0x20B850: a car's contact with the edge of the course (assumed from the arithmetic: a wheel point that falls behind the plane of the
// segment's side is pushed back and the car's velocity is turned into that plane's frame, damped and turned back). For each of the
// car's four wheel points the original puts the point into the segment's frame (0x20B4F8, segment_frame.h), which gives a depth along
// the frame's forward side and one along its backward side; only the side the frame was made for is fresh, the other is the value of
// the last call that made it for that side, and the original reads both. A depth under zero on either side means contact (the forward
// one is looked at first). The car is moved out along the normal of that side by the depth (pushOut), and the velocity through the
// frame of the normal's pitch and yaw has its first component scaled, its second kept from going negative and its third set to a
// constant before it is turned back (settleVelocity). The roles are assumed. Pure functions of values; where the values live is in
// tests/v1/thunks/thunk_20b850.cpp and docs/behaviour/fields-car.md. `table` is the callable `float(std::int32_t)` that reads the
// game's arctangent table (core/atan_table.h).
#include "core/rotation.h"
#include "core/vec4.h"
#include "sim/attitude.h"

namespace kamata::sim {

inline constexpr float kContactReach = 3.0f;      // an immediate of the instructions
inline constexpr float kContactSettle = -8.0f;    // the third component of the velocity after a contact

// Whether the wheel points are tested at all: not when the car's backward extent taken from 3 is below its `height` (both assumed
// from the arithmetic; the original also clears a flag halfword first, which the thunk does).
inline bool contactsTested(float backwardExtent, float height) { return !((-backwardExtent) + kContactReach < height); }

enum class ContactSide { None, Forward, Backward };

// Which side to respond to: the forward depth if it is under zero, else the backward one (either may be the stale one).
inline ContactSide contactSide(float forwardDepth, float backwardDepth) {
  if (forwardDepth < 0.0f) return ContactSide::Forward;
  if (backwardDepth < 0.0f) return ContactSide::Backward;
  return ContactSide::None;
}

// The car's position moved out along the normal by the depth (the push, the normal times the depth, is also left in the original's work record, where nothing
// reads it: behaviour/scratch-census.md).
inline core::Vec4 pushOut(const core::Vec4& normal, float depth, const core::Vec4& position) { return core::add(position, core::scale(normal, depth)); }

// The velocity turned into the frame of the surface the normal belongs to (by the yaw then the pitch of the normal), with its first component scaled by
// `damping`, its second not negative and its third `kContactSettle`, and turned back. The angles, the two turns and the velocity in the surface's frame are
// also left in the original's work record, where nothing reads them.
template <class Table>
core::Vec4 settleVelocity(const core::Vec4& normal, const core::Vec4& velocity, float damping, Table table) {
  const DirectionAngles angles = directionAngles(normal, table);
  core::Vec4 turned = core::transform(core::yawPitchTurn(angles.pitch, angles.yaw), velocity);
  turned.x = turned.x * damping;
  turned.z = kContactSettle;
  if (turned.y < 0.0f) turned.y = 0.0f;
  return core::transform(core::yawPitchInverse(angles.pitch, angles.yaw), turned);
}

}  // namespace kamata::sim
