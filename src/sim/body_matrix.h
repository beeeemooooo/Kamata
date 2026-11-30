#pragma once
// The matrix the car pass (0x201540) puts in the draw record for a car, which the cull (car_cull.h) and the draw read: the car's pose as the picture draws it
// (docs/behaviour/draw-select.md 6).
#include "core/rotation.h"
#include "core/vec4.h"

namespace kamata::sim {

// The matrix the car pass puts in the draw record (0x201540, up to its copy at 0x201DD8): the car's centre offset (its +0x490: 0, the ride bias, half the first mount's z) negated
// and times the ride scale (+0x4A8, 16) as a translation, turned about z, x and y by minus the car's three angles (+0x20, +0x24, +0x28), moved by the car's position (+0),
// and put through the body's scale unit (+0x4AC, 1.0: assumed, from the car build). The original first brings each angle back into range and writes it to the car when
// it was out (not ported: the tree keeps them in range, which the lockstep of the record checks).
inline core::Mat4 bodyMatrix(const core::Vec4& angles, const core::Vec4& position, const core::Vec4& centreOffset, float rideScale, float unit) {
  const core::Vec4 offset = core::scale({-centreOffset.x, -centreOffset.y, -centreOffset.z, 1.0f}, rideScale);
  core::Mat4 m = core::translated(core::identity(), offset);
  m = core::rotateRows(core::rotationZ(-angles.z), m);
  m = core::rotateRows(core::rotationX(-angles.x), m);
  m = core::rotateRows(core::rotationY(-angles.y), m);
  m = core::translated(m, position);
  const core::Mat4 scaleMatrix = {{{unit, 0.0f, 0.0f, 0.0f}, {0.0f, unit, 0.0f, 0.0f}, {0.0f, 0.0f, unit, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}}};
  return core::rotateRows(m, scaleMatrix);
}

}  // namespace kamata::sim
