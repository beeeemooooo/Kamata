#pragma once
// The state half of the physics of a car (docs/behaviour/setup-and-seed.md 6.1 and 6.2, batch S2): 0x2199E0 sets the wheels' starting travel and the car's own
// random stream here; its other words (the mass, the inertia, the limits, the refs to the specification, the wheels' springs, damping and `travelMax`) are the
// car's body and are made by `car_body.h` (simstate.md 7.14). The records of the specification are `SimData` (simstate.md 3): a ref is a guest pointer in the V1 thunk and
// an index in `sim::setup`.
//
// The handling record a car points at is scaled once by 0x2199E0, at the first car built from the specification, when its flag word is zero. In every
// snapshot the specifications of the cars in play have the flag set and the unused ones have it clear (setup-and-seed 4.2), so `SimData` holds a
// specification in the form after that scaling and the one-time step belongs to the loader (`scaleHandling`, applied to every specification): the
// stage does not change the specification, and the specification of a car in play is what the original's would be after its set-up.
#include <array>
#include <cstddef>
#include <cstdint>

#include "core/float_bits.h"
#include "sim/car_build.h"
#include "sim/car_record.h"
#include "sim/car_spec_record.h"
#include "sim/handling_record.h"
#include "sim/random.h"
#include "sim/wheel.h"

namespace kamata::sim {

// The game's constants of the physics (gp - 0x7990 .. - 0x797C).
struct CarPhysicsConstants {
  float inertiaX, inertiaYZ;    // gp - 0x798C, - 0x7990
  float damperNumerator;        // gp - 0x7988: times a specification's damper base
  float damperDivisor;          // gp - 0x7984
  float springNumerator;        // gp - 0x7980: the weight on a wheel pair, and the limits
  float handlingScale;          // gp - 0x797C: 1/3.6, applied once to a handling record that has not been scaled
};
inline constexpr CarPhysicsConstants kGameCarPhysicsConstants = {0.00125f, 0.002f, 9.8f, 0.3f, 9.8f, core::bitsToFloat(0x3E8E38E4u)};  // the last is about 1/3.6 (km/h to m/s), as the game holds it

// The state half of 0x2199E0: the wheels' starting travel (and the travel they keep as the previous one) is the model's (`startTravel`, `modelTravel`: not the
// body's `travelMax`, which has the specification's wheel size added), and the car's own random stream is seeded. The springs, the damping and `travelMax` are
// the wheels' body (`applyWheelSuspension`).
inline void setCarPhysics(Car& car, const ModelTravel& startTravel, RandomStream& stream) {
  for (std::size_t i = 0; i < kWheelCount; ++i) {
    car.wheels[i].suspension.travel = startTravel[i];
    car.wheels[i].suspension.previousTravel = startTravel[i];
  }
  car.randomState = stream.value();
}

// 0x219BA8's state half: a computer-driven car keeps the float of its specification that the launch assist counts down.
inline void startLaunch(Car& car, const CarSpec& spec) { car.launchRemaining = spec.aiFactor; }

// The one-time scaling of a handling record that the original does at the first car built from its specification (0x2199E0, setup-and-seed 4.2): while
// the flag word is zero, the record's speed cap is multiplied by the game's constant (km/h to m/s) and the flag is set. The thunk of 0x2199E0 applies it to
// the guest records; the loader applies it to every specification, so that a specification of SimData is in the form the original has after its set-up.
inline void scaleHandling(Handling& handling, std::uint32_t& scaledFlag, const CarPhysicsConstants& constants) {
  if (scaledFlag != 0) return;
  scaledFlag = 1;
  handling.speedCap = handling.speedCap * constants.handlingScale;
}

}  // namespace kamata::sim
