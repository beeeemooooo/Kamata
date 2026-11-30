#pragma once
// 0x207570: the angles of an orientation (a camera's or a car body's, assumed) are moved by a change, with limits. The angles are
// turned into a frame (about z, then x, then y, each by minus the angle). When the change in x is at least a limit, a forward and a
// down direction are turned by the change about x and then by the frame, and the new angles are the ones that aim them (0x207438,
// aimAngles); otherwise the angles stay. The frame is made again from the angles so far, and when the change in y is at least the second
// limit, the directions are turned by the change about y and by that frame and the angles aim them again. When the change in z is at
// least the second limit, it is added to the third angle. The roles are assumed. Pure function of values; where the values live is in
// tests/v1/thunks/thunk_207570.cpp and docs/behaviour/fields-car.md. `table` is the callable `float(std::int32_t)` that reads the game's
// arctangent table.
#include "core/math_library.h"
#include "core/rotation.h"
#include "core/vec4.h"
#include "sim/attitude.h"

namespace kamata::sim {

// The sign bit cleared in the x, y and z lanes (vabs.xyz, so -0.0 becomes +0.0). The original leaves the w lane at what its register held
// (its stored value is the vector unit register's, assumed zero here: V0 starts the registers at zero and cannot tell).
inline core::Vec4 absoluteXYZ(const core::Vec4& v) { return {core::absolute(v.x), core::absolute(v.y), core::absolute(v.z), 0.0f}; }

struct OrientationInputs {
  core::Vec4 angles;               // the current angles
  core::Vec4 change;
  float limitFirst, limitSecond;
};

// The new angles. The two directions the step turns are made at each call (the original keeps them, and the last frame and aim, in its work
// record, where nothing reads them: behaviour/scratch-census.md); their w lanes start at zero, as the work record's are after its clear.
template <class Table>
core::Vec4 orientationStep(const OrientationInputs& in, Table table) {
  const core::Vec4 absoluteChange = absoluteXYZ(in.change);
  const core::Vec4 forward{0.0f, 0.0f, 1.0f, 0.0f}, down{0.0f, -1.0f, 0.0f, 0.0f};
  float forwardW = 0.0f, downW = 0.0f;
  core::Vec4 angles = in.angles;
  if (in.limitFirst <= absoluteChange.x) {
    const core::Mat4 first = core::frameOfAngles(in.angles);
    const core::Mat4 about = core::turnedAboutX(-in.change.x);
    const AimAngles aim = aimAngles(core::transform(first, core::transform(about, forward)), core::transform(first, core::transform(about, down)), table);
    angles = {aim.pitch, aim.yaw, aim.roll, 1.0f};
    forwardW = aim.first.w;  // the original wrote the normalised directions back, with a w of zero
    downW = aim.second.w;
  }
  const core::Mat4 frame = core::frameOfAngles(angles);
  if (in.limitSecond <= absoluteChange.y) {
    const core::Mat4 about = core::turnedAboutY(-in.change.y);
    const core::Vec4 turnedForward{0.0f, 0.0f, 1.0f, forwardW}, turnedDown{0.0f, -1.0f, 0.0f, downW};
    const AimAngles aim = aimAngles(core::transform(frame, core::transform(about, turnedForward)), core::transform(frame, turnedDown), table);
    angles = {aim.pitch, aim.yaw, aim.roll, 1.0f};
  }
  if (in.limitSecond <= absoluteChange.z) angles.z = angles.z + in.change.z;
  return angles;
}

}  // namespace kamata::sim
