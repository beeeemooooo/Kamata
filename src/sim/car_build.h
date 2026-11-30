#pragma once
// Building a car for a race (docs/behaviour/setup-and-seed.md 6.1 and 6.2, batch S2): the geometry and the four wheels from the car's model block
// (0x219588, inside 0x219538), the physics constants from its specification (0x2199E0), and the two small functions that keep the specification of a
// player's car and of an AI car (0x219BA0, 0x219BA8). A car record starts zeroed (a `SimState` element, or the clear that 0x219538 makes); these
// functions fill it. Pure functions of the model, the specification, the game's constants and the refs.
//
// What the original stores and the simulation does not keep (the words of the car that no function of the update tree reads: the offset vector's x, z
// and w, the unit at +0x4AC, the ride vectors' other lanes, three constants at +0xC70) is not stored; V0 masks those bytes (v0_case_car.cpp). The roles are assumed.
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "core/vec4.h"
#include "sim/car_model_record.h"
#include "sim/car_record.h"
#include "sim/wheel.h"

namespace kamata::sim {

// The game's constants of the geometry (the floats of its data section at gp - 0x799C, - 0x7998 and - 0x7994; the values are those of the oracle's snapshots,
// the same in the nine windows).
struct CarBuildConstants {
  float rideBias;   // the car's offset in y, and the bias the wheels' mounts are moved by
  float snapLimit;  // a wheel's spread input smaller than this in x is taken as a unit
  float rearInset;  // how much nearer the rear wheel points are than the rear corners
};
inline constexpr CarBuildConstants kGameCarBuildConstants = {-0.3f, 0.1f, 0.35f};

inline constexpr float kRideScale = 16.0f;  // the car's scale of a wheel's ride value (car +0x4A8)

// One wheel as 0x219588 builds it.
struct BuiltWheel {
  core::Vec4 rideVector;    // the model's mount times the ride scale, w one: its y is Wheel::rideValue (the other lanes are kept by the original, not read)
  core::Vec4 mount;         // WheelBody::mount
  float travel;             // WheelBody::travelMax (the model's travel: the specification's wheel size is added later) and suspension.travel
  core::Vec4 anchor;
  core::Vec4 spreadInput;
  float lift;               // WheelBody::lift
  core::Vec4 footprint;     // the car's corner and the wheel point of this wheel
  core::Vec4 wheelPoint;
};

struct BuiltCar {
  std::int32_t index;
  float rideScale;
  core::Vec4 centreOffset;  // (0, rideBias, half the first mount's z, 1): the car's +0x490, which the points and mounts are moved by (only rideBias is kept)
  std::array<BuiltWheel, kWheelCount> wheels;
};

// The car's centre offset (its +0x490): 0, the ride bias and half the z of the first mount (after the pair swap `buildCarGeometry` makes). The draw's matrix reads it.
inline core::Vec4 centreOffsetOf(const CarModel& model, const CarBuildConstants& constants) {
  const float frontZ = model.anchors[0].z < model.anchors[2].z ? model.anchors[2].z : model.anchors[0].z;
  return {0.0f, constants.rideBias, frontZ * 0.5f, 1.0f};
}

// 0x219588: the car's geometry from its model block. The two pairs of mounts are swapped when the second pair has the larger z (the front pair is wheels 0 and 1); the
// wheels' travel is the smaller of the model's two; each wheel's mount, anchor, spread input (a unit in x when it is small), lift, corner and wheel point
// come from the model and are moved by the centre offset.
inline BuiltCar buildCarGeometry(const CarModel& model, const CarBuildConstants& constants, std::int32_t index) {
  std::array<core::Vec4, 4> mounts = {model.anchors[0], model.anchors[1], model.anchors[2], model.anchors[3]};
  if (mounts[0].z < mounts[2].z) {
    std::swap(mounts[0], mounts[2]);
    std::swap(mounts[1], mounts[3]);
  }
  const float travel = model.travelFirst < model.travelSecond ? model.travelFirst : model.travelSecond;
  BuiltCar built{};
  built.index = index;
  built.rideScale = kRideScale;
  built.centreOffset = centreOffsetOf(model, constants);
  for (std::size_t i = 0; i < kWheelCount; ++i) {
    const core::Vec4& v = mounts[i];
    BuiltWheel& wheel = built.wheels[i];
    const bool front = i < 2;
    wheel.travel = travel;
    core::Vec4 mount = core::subtract({v.x, v.y - travel, v.z, 1.0f}, built.centreOffset);
    mount.w = 1.0f;
    wheel.mount = mount;
    wheel.lift = front ? model.liftFront : model.liftRear;
    core::Vec4 spread = v;
    const float x = spread.x;
    if ((x < 0.0f ? -x : x) < constants.snapLimit) spread.x = x < 0.0f ? -1.0f : 1.0f;
    wheel.spreadInput = core::subtract(spread, built.centreOffset);
    wheel.rideVector = core::scale(v, kRideScale);
    wheel.rideVector.w = 1.0f;
    const float side = (i & 1) == 0 ? model.sideFirst : model.sideSecond;
    const float reach = front ? model.reachFront : model.reachRear;
    core::Vec4 corner = core::subtract({side, model.cornerHeight, reach, 0.0f}, built.centreOffset);
    corner.w = 1.0f;
    wheel.footprint = corner;
    core::Vec4 point = core::subtract({side, model.cornerHeight, front ? reach : reach - constants.rearInset, 0.0f}, built.centreOffset);
    point.w = 1.0f;
    wheel.wheelPoint = point;
    wheel.anchor = {mount.x, mount.y + travel, mount.z, 1.0f};
  }
  return built;
}

// The model's travel of each wheel (`BuiltWheel::travel`): the body's `travelMax` is this plus the specification's wheel size, the state's starting travel is
// this; the two halves of 0x2199E0 take it as one array so that neither depends on what the other has written.
using ModelTravel = std::array<float, kWheelCount>;
inline ModelTravel modelTravel(const BuiltCar& built) {
  ModelTravel travel{};
  for (std::size_t i = 0; i < kWheelCount; ++i) travel[i] = built.wheels[i].travel;
  return travel;
}

// The state words of the car record that 0x219588 sets (the identity matrices and what the wheels start with); the words that are the car's body (the wheels'
// mounts, travel and lift among them) are `applyBuiltBody` (car_body.h).
inline void applyBuiltCar(Car& car, const BuiltCar& built) {
  car.carMatrix = core::identity();
  car.frameRotation = core::identity();
  for (std::size_t i = 0; i < kWheelCount; ++i) {
    const BuiltWheel& from = built.wheels[i];
    Wheel& wheel = car.wheels[i];
    wheel.rideValue = from.rideVector.y;
    wheel.suspension.travel = from.travel;
    wheel.anchor = from.anchor;
    wheel.spreadInput = from.spreadInput;
  }
}

}  // namespace kamata::sim
