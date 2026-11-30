#pragma once
// What the car pass (0x201540) leaves the car's draw: the matrix of the body and, for each wheel, the vector the draw puts the wheel at (`carDrawFrame`, the one function that makes them), so that
// the race's adapter, the frame tools and the lockstep against the original's draw record all call the same function (docs/behaviour/view.md 1).
#include <array>

#include "core/vec4.h"
#include "sim/body_matrix.h"
#include "sim/car_build.h"
#include "sim/car_record.h"
#include "sim/race.h"
#include "sim/shadow_frame.h"
#include "sim/wheel_aim.h"

namespace kamata::sim {

// The body's scale unit (car +0x4AC, 1.0: assumed from the car build, which the lockstep checks against the cars' words).
inline constexpr float kBodyUnit = 1.0f;

// Where the draw puts a wheel in the car's mesh frame (0x201540 adds the vector at the start of the wheel's record to its matrix): the model's mount times the ride scale
// (`BuiltWheel::rideVector`) with the height the suspension has left in `Wheel::rideValue`. The body is drawn with `bodyMatrix`, which shifts the mesh by the centre offset;
// the wheel's vector is in the unshifted mesh frame, so both end in one frame.
inline core::Vec4 wheelDrawAnchor(const BuiltWheel& built, float rideValue) { return {built.rideVector.x, rideValue, built.rideVector.z, 1.0f}; }

struct CarDrawFrame {
  core::Mat4 pose;                                  // the draw record's matrix (`bodyMatrix`)
  std::array<core::Vec4, kWheelCount> wheelAnchors;  // in the car's wheel order
  std::array<WheelAim, kWheelCount> aims;            // each wheel's yaw and camber (`wheelAim`), made by `carDrawFrames`
  ShadowFrame shadow;                                // the shadow's frame (`shadowFrame`: `0x201540`'s `+4`, `+0x50`), made by `carDrawFrames`
  std::uint32_t player = 0;                          // the car word +0x4B0: the status record the car's lamps, glow and trails read (`CarBody::player`), set by `carDrawFrames`
};

// `angles` and `position` are the car's words (+0x20, +0), `built` its model's build, `rideValues` the wheels' height words (`Wheel::rideValue`).
inline CarDrawFrame carDrawFrame(const core::Vec4& angles, const core::Vec4& position, const BuiltCar& built, const std::array<float, kWheelCount>& rideValues) {
  CarDrawFrame frame;
  frame.pose = bodyMatrix(angles, position, built.centreOffset, built.rideScale, kBodyUnit);
  for (std::size_t w = 0; w < kWheelCount; ++w) frame.wheelAnchors[w] = wheelDrawAnchor(built.wheels[w], rideValues[w]);
  return frame;
}

// The draw frame of every car of the pool for one tick, made once at the tick's entry (`stepViewedRaceTick`, `stepDemoRaceTick`: `carDrawFrames`, car_draw_frames.h; register D81). The cull, the light trails and the view's
// adapter read it. `serial` counts the tick the frames were made for (the one before's plus one): the adapter refuses frames it has already shown, so a tick whose frames were not made is an error and not a stale picture.
struct CarDrawFrames {
  std::array<CarDrawFrame, static_cast<std::size_t>(kMaxRaceCars)> cars;
  std::uint64_t serial = 0;

  CarDrawFrame& operator[](std::size_t i) { return cars[i]; }
  const CarDrawFrame& operator[](std::size_t i) const { return cars[i]; }
};

}  // namespace kamata::sim
