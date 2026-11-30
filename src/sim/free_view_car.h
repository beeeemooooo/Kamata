#pragma once
// The replay's free view 2 (docs/behaviour/demo-camera.md 6a; the game's 0x200F60 and 0x201028, called by 0x2413D8 with the followed car): the camera rides the car's driver view and turns about the car's
// up axis by an angle the pad steers (the held buttons, an analog stick, or a wheel, by the player's control scheme). A pure stage over what it reads (`FreeViewCarInput`) so that the V0 feeds it
// from the original's memory. Its words (0x1DBFCA0 .. 0x1DBFCBC, `FreeViewCarState`) are not in `SimState`: they survive the replay's start (`0x240F68` clears 0x1D691B0 .. 0x1D69200 only), so the caller keeps them.
// [code] only in the recordings: the pad branches (the pad is idle in `k6-replay-cam`); the V0 of 0x201028 fuzzes the scheme and the buttons.
#include <cstdint>

#include "core/angle.h"
#include "core/rotation.h"
#include "core/trig.h"
#include "sim/attitude.h"
#include "sim/camera_constants.h"
#include "sim/camera_pose.h"
#include "sim/camera_stage.h"
#include "sim/free_view_car_state.h"
#include "sim/free_view_pad.h"

namespace kamata::sim {

struct FreeViewCarInput {
  CameraInput camera;              // the followed car as the driver view reads it (`camera.car`)
  core::Mat4 carMatrix;            // +0x3E0
  std::int32_t carSlot = 0;        // the car's place in the race's list (0x200F60's argument)
  std::uint32_t frameWord = 0;     // 0x334DE0
  float timeStep = 0.0f;           // 0x334D64
  FreeViewPad pad;
};

namespace free_car_detail {

// The stick's and the wheel's reading (-127 .. 127, from `stickPressure` and `wheelReading`) is taken as a fraction of this (the range's end, as a float).
inline constexpr float kRescaledFullScale = 127.0f;

inline float wrapped(float angle, float upper, float upperBy, float lower, float lowerBy) {
  if (upper < angle) return angle - upperBy;
  if (angle < lower) return angle + lowerBy;
  return angle;
}

// Scheme 3: the wheel's position (against its rest position and the setup's dead zone and full scale) turns the angle at a rate over the time step. The rate word is also the angle's upper bound.
inline void stepWheel(FreeViewCarState& s, const FreeViewPad& pad, float dt, const FreeCarConstants& c) {
  const std::int32_t axis = wheelReading(pad);
  s.angle = s.angle - (static_cast<float>(axis) / kRescaledFullScale) * (dt * c.wheelRate);
  if (c.wheelRate < s.angle) s.angle = s.angle - c.wheelUpperBy;
  else if (s.angle < c.wheelLower) s.angle = s.angle + c.wheelLowerBy;
  s.cap = s.angle;
}

// Scheme 4 (the caller refuses `unmodelledAxis` before): the axis word turns a target (`cap`, kept within two pairs of bounds), which the angle follows by a part of the difference. The axis rate word is also
// the target's first upper bound.
inline void stepAxis(FreeViewCarState& s, const FreeViewPad& pad, float dt, const FreeCarConstants& c) {
  s.cap = s.cap - (static_cast<float>(pad.axis) / kRescaledFullScale) * c.axisRate;
  if (c.axisRate < s.cap) s.cap = s.cap - c.axisUpperBy;
  else if (s.cap < c.axisLower) s.cap = s.cap + c.axisLowerBy;
  if (c.capUpper < s.cap) s.cap = s.cap - c.capUpperBy;
  else if (s.cap < c.capLower) s.cap = s.cap + c.capLowerBy;
  s.angle = s.angle + (core::angleDifference(s.cap, s.angle) * dt) / c.axisDivisor;
  if (c.angleUpper < s.angle) s.angle = s.angle - c.angleUpperBy;
  else if (s.angle < c.angleLower) s.angle = s.angle + c.angleLowerBy;
}

// Scheme 2: the stick's pressure turns the angle up or down while the rise or the fall button is held. The lower bound pair is the digital scheme's too.
inline void stepStick(FreeViewCarState& s, const FreeViewPad& pad, float dt, const FreeCarConstants& c) {
  using namespace free_view_pad_detail;
  if ((pad.reading.buttons & kRiseButton) != 0) s.angle = s.angle + (static_cast<float>(stickPressure(pad, kRisePressure)) / kRescaledFullScale) * (dt * c.stickRise);
  if ((pad.reading.buttons & kFallButton) != 0) s.angle = s.angle - (static_cast<float>(stickPressure(pad, kFallPressure)) / kRescaledFullScale) * (dt * c.stickFall);
  s.angle = wrapped(s.angle, c.stickUpper, c.stickUpperBy, c.lower, c.lowerBy);
  s.cap = s.angle;
}

// Schemes 0, 1 and the rest: the held rise and fall buttons turn the angle at fixed rates.
inline void stepDigital(FreeViewCarState& s, const FreeViewPad& pad, float dt, const FreeCarConstants& c) {
  using namespace free_view_pad_detail;
  if ((pad.reading.buttons & kRiseButton) != 0) s.angle = s.angle + dt * c.digitalRise;
  if ((pad.reading.buttons & kFallButton) != 0) s.angle = s.angle - dt * c.digitalFall;
  s.angle = wrapped(s.angle, c.digitalUpper, c.digitalUpperBy, c.lower, c.lowerBy);
  s.cap = s.angle;
}

}  // namespace free_car_detail

// 0x201028's filter: steps the angle by the pad (the scheme's branch) and brings it into range. Scheme 4 reads the pad's axis word, which the simulation's pad record does not keep: the caller refuses
// `FreeViewPad::unmodelledAxis` with that scheme before (`stepDemoCameraStage`), so this does not.
inline void stepFreeViewAngle(FreeViewCarState& s, const FreeViewCarInput& in, const FreeCarConstants& constants) {
  using namespace free_car_detail;
  const FreeViewPad& pad = in.pad;
  const float dt = in.timeStep;
  switch (schemeOf(pad)) {
    case FreeViewScheme::Wheel: stepWheel(s, pad, dt, constants); break;
    case FreeViewScheme::Axis: stepAxis(s, pad, dt, constants); break;
    case FreeViewScheme::Stick: stepStick(s, pad, dt, constants); break;
    case FreeViewScheme::Digital: stepDigital(s, pad, dt, constants); break;
  }
}

// 0x200F60 and 0x201028: what the camera is left with. Writes the far and near planes, the focal length, the eye and the angles of `camera`; `s` is the filter. Needs the atan table the angles use.
template <class Table>
void stepFreeViewCar(FreeViewCarState& s, CameraState& camera, const FreeViewCarInput& in, const CameraConstants& constants, Table table) {
  std::int32_t apart = static_cast<std::int32_t>(in.frameWord - static_cast<std::uint32_t>(s.counter));   // the game's signed difference, negated when below zero
  if (apart < 0) apart = static_cast<std::int32_t>(0u - static_cast<std::uint32_t>(apart));
  camera.farDistance = constants.freeCar.farDistance;
  camera.nearDistance = 1.0f;
  s.counter = in.frameWord;
  if (apart != 1 || s.car != in.carSlot) s = FreeViewCarState{in.carSlot, in.frameWord, 0.0f, 0.0f, {0.0f, 0.0f}};
  s.car = in.carSlot;
  stepFreeViewAngle(s, in, constants.freeCar);
  CameraState posed = camera;
  posed.lookingBack = false;   // 0x2001B8 is the driver's pose only
  stepDriverView(posed, in.camera, constants);   // its far plane and flags are not 0x2001B8's: only the focal length and the eye are taken
  camera.focal = posed.focal;
  camera.eye = posed.eye;
  const float turned = -s.angle;
  core::Vec4 first{core::gameSin(turned), 0.0f, core::gameCos(turned), 0.0f};
  core::Vec4 second{0.0f, -1.0f, 0.0f, 0.0f};
  first = core::transform(in.carMatrix, first);
  second = core::transform(in.carMatrix, second);
  const AimAngles aim = aimAngles(first, second, table);
  camera.angles = core::scale(core::Vec4{aim.pitch, aim.yaw, aim.roll, 1.0f}, -1.0f);
}

}  // namespace kamata::sim
