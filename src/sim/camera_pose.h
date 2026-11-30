#pragma once
// The race camera's poses as pure functions of the viewed car (ports of 0x2001B8, the view from the car, and 0x200338, the look back, and of the matrix of 0x220C88 that 0x220E10 builds from the pose).
// Expressions keep the original's order and use the game's own rotation and matrix functions of `core` (V0 against the generated functions, tests/v4/camera_v0.cpp).
// The eye and the car's position are in 1/16 of a world unit; the lanes that the picture does not use (w) are kept, because the original stores them and the lockstep
// compares them.
#include "core/rotation.h"
#include "core/vec4.h"
#include "sim/camera_constants.h"
#include "sim/wrap_bounds.h"

namespace kamata::sim {

struct CameraPose {
  core::Vec4 eye;      // the camera's position (0x1DE0E20)
  core::Vec4 angles;   // the camera's angles (0x1DE0E10)
};

// Where the camera stands relative to the car: a point `depth` world units along the car's z, scaled to the eye's units, carried through the car's frame (the
// identity moved by it and then turned about z, x and y by the car's angles negated, 0x2CA498 and the three turns), and taken as the moved matrix's translation row.
inline core::Vec4 eyeOffsetThroughCar(const core::Vec4& carAngles, float depth, float positionScale) {
  core::Vec4 along{0.0f, 0.0f, 0.0f, 1.0f};
  along.z = depth;
  core::Mat4 frame = core::translated(core::identity(), core::scale(along, positionScale));
  frame = core::rotateRows(core::rotationZ(-carAngles.z), frame);
  frame = core::rotateRows(core::rotationX(-carAngles.x), frame);
  frame = core::rotateRows(core::rotationY(-carAngles.y), frame);
  return core::transform(frame, {0.0f, 0.0f, 0.0f, 1.0f});
}

// 0x2001B8, the view from the car (mode 0): the eye one world unit short of the front footprint corner along the car's own z (the corner's z is +2.2 at the stock cars:
// observed, the eye ends up about 1.2 units from the car's position), raised by `driverDrop` (a lower y: the game's y runs down), looking along the car: the camera's
// angles are the car's negated.
inline CameraPose driverPose(const core::Vec4& bodyPosition, const core::Vec4& carAngles, float footprintFront, float positionScale, float driverDrop) {
  core::Vec4 eye = core::add(bodyPosition, eyeOffsetThroughCar(carAngles, footprintFront - 1.0f, positionScale));
  eye.y = eye.y - positionScale * driverDrop;
  return {eye, core::scale(carAngles, -1.0f)};
}

// 0x200338, looking back: the eye one world unit short of the rear footprint corner's z (-2.3 at the stock cars: the eye is 1.3 units behind the car's position, inside
// the car), raised by `lookBackDrop`. The heading is turned half a turn and wrapped; the pitch and the roll are the car's own sign reversed and then negated with the rest,
// so they end as the car's (the camera's angles are (x, -wrapped y, z) of the car's).
inline CameraPose lookBackPose(const core::Vec4& bodyPosition, const core::Vec4& carAngles, float footprintRear, float positionScale, const CameraConstants& constants) {
  core::Vec4 eye = core::add(bodyPosition, eyeOffsetThroughCar(carAngles, footprintRear + 1.0f, positionScale));
  eye.y = eye.y - positionScale * constants.lookBackDrop;
  core::Vec4 angles = carAngles;
  angles.y = wrapBy(angles.y + constants.lookBackWrap.high, constants.lookBackWrap);
  angles.x = -angles.x;
  angles.z = -angles.z;
  return {eye, core::scale(angles, -1.0f)};
}

// 0x220C88: the world-to-view matrix of a pose: the identity turned about y, x and z by the angles negated, its translation row the eye negated carried through those
// turns (w lane 1). Taken by 0x220E10, which the camera driver runs last.
inline core::Mat4 worldToView(const core::Vec4& angles, const core::Vec4& eye) {
  core::Mat4 view = core::rotateRows(core::rotationY(-angles.y), core::identity());
  view = core::rotateRows(core::rotationX(-angles.x), view);
  view = core::rotateRows(core::rotationZ(-angles.z), view);
  view.row[3] = core::transform(view, {-eye.x, -eye.y, -eye.z, 1.0f});
  return view;
}

}  // namespace kamata::sim
