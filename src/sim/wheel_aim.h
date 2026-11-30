#pragma once
// The angles the car pass (0x201540) turns each wheel's frame by besides its spin: the camber (a turn about the car's z axis) and, for the front pair, the steering as
// the orientation step (0x207570) aims it (docs/behaviour/car-draw-passes.md 8; register D101, D117). The constants are the words at 0x332818 to 0x332834 (gp - 0x7E58 on).
//
//   front wheel w (0 left, 1 right): angles = (pitch, 0, roll[w] when the car's class is below 0x11, else 0), change = (0, steering, 0); 0x207570 gives the new angles;
//     the frame is spin (x), then z by minus the new roll, then y by minus the new yaw.
//   rear wheel: the frame is spin (x), then z by the wheel's constant when the class is below 0x11 (no step, no sign change).
//
// The fixed piece beside a wheel (the frame without the spin) turns by the same angles: the game keeps a word for it of its own (gp - 0x7E48, - 0x7E40 for the rear), which
// equals the spinning wheel's on the disc (both +2 degrees on the left, -2 on the right; the lockstep over the draw record's matrices checks it).
#include <cassert>
#include <cstddef>
#include <cstdint>

#include "sim/constants/body.h"
#include "sim/orientation_step.h"

namespace kamata::sim {

inline constexpr std::uint32_t kCamberBelowClass = 0x11;  // the cars of a class from here on are drawn without camber (the car word +0x4B4, `CarBody::carClass`)

struct WheelAim {
  float yaw = 0.0f;     // the turn about the car's up axis (y) the frame applies by its negative: the steering the step leaves, zero for a rear wheel
  float camber = 0.0f;  // the turn about the car's z axis the frame applies as it is (for the front pair the negative of the step's roll)
};

// `wheel` is the wheel's index in the car's order, 0 to 3 (the first two are the front pair); `steering` the wheel's steering angle (a rear wheel's is not read).
template <class Table>
WheelAim wheelAim(const WheelAimConstants& constants, const OrientationLimits& limits, std::uint32_t carClass, std::size_t wheel, float steering, Table table) {
  assert(wheel < 4);
  const bool cambered = carClass < kCamberBelowClass;
  WheelAim aim;
  if (wheel >= 2) {
    if (cambered) aim.camber = constants.rearRoll[wheel - 2];
    return aim;
  }
  const core::Vec4 angles = orientationStep({.angles = {constants.pitch, 0.0f, cambered ? constants.frontRoll[wheel] : 0.0f, 0.0f},
                                             .change = {0.0f, steering, 0.0f, 0.0f},
                                             .limitFirst = limits.first,
                                             .limitSecond = limits.second},
                                            table);
  aim.yaw = angles.y;
  aim.camber = 0.0f - angles.z;
  return aim;
}

}  // namespace kamata::sim
