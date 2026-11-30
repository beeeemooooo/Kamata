#pragma once
// The makers of a car's body (simstate.md 7.14, register row D18): what the original's set-up writes into a car's record once and no function of the update
// tree writes again. 0x219588 gives the geometry (the footprint, the wheel points, the ride bias and scale, the car's number, each wheel's mount, lift and the
// model's travel), 0x219FF8 and 0x21A150 the lowering of the lowered model's lift, 0x2199E0 the mass, the inertia, the limits, the refs to the specification and
// the wheels' suspension (`travelMax`, the springs, the dampers), 0x219BA0 and 0x219BA8 the refs of a player's car and of a computer-driven one (and the line-up's catch-up limits
// in two modes), 0x21A7F0 the roles (variant, player flag, number in the race) and the creation of a player's car the gearbox choice. The loader calls these for the
// cars of a race (`load::loadCarBodies`) and the V1 thunks of the original's functions call the same kernels over the guest's record; `sim::setup` reads the
// result from `SimData::carBodies` and writes none of it. The state half of each function stays in `car_build.h`, `car_physics.h` and `car_creation.h`.
#include <cstddef>
#include <cstdint>
#include <iterator>

#include "core/race_mode.h"
#include "sim/car_body_record.h"
#include "sim/car_build.h"
#include "sim/car_model_record.h"
#include "sim/car_physics.h"
#include "sim/car_spec_record.h"
#include "sim/creation_constants.h"
#include "sim/cars_by_ref.h"
#include "sim/line_up_record.h"
#include "sim/race.h"
#include "sim/race_mode_rules.h"
#include "sim/race_record.h"
#include "sim/sim_data.h"

namespace kamata::sim {

// 0x219588's words of the body, from the geometry it built: the car's number, the ride bias and scale, the footprint and the wheel points, and each wheel's
// mount, lift and travel (the model's: `applyBodyPhysics` adds the specification's wheel size to it).
inline void applyBuiltBody(CarBody& body, const BuiltCar& built) {
  body.player = static_cast<std::uint32_t>(built.index);
  body.rideBias = built.centreOffset.y;
  body.rideScale = built.rideScale;
  for (std::size_t i = 0; i < kWheelCount; ++i) {
    body.footprint[i] = built.wheels[i].footprint;
    body.wheelPoints[i] = built.wheels[i].wheelPoint;
    body.wheels[i].mount = built.wheels[i].mount;
    body.wheels[i].travelMax = built.wheels[i].travel;
    body.wheels[i].lift = built.wheels[i].lift;
  }
}

// The lowered model's wheels sit lower: 0x219FF8 and 0x21A150 reduce each wheel's lift by `lowering` (the creation's word for a player's car or for a computer's)
// when the car's model is the game's lowered one.
inline void applyLowering(CarBody& body, std::int32_t carClass, float lowering) {
  if (carClass != kLoweredCarClass) return;
  for (WheelBody& wheel : body.wheels) wheel.lift = wheel.lift - lowering;
}

// The wheels' suspension of 0x2199E0: each wheel's `travelMax` is the model's travel plus the specification's wheel size, the dampers come from the
// specification's bases, the lever ratio is the game's, and the spring rates from the car's mass, the mounts' z (the front pair is wheels 0 and 1; the mounts are
// `applyBuiltBody`'s) and the wheel size. Everything is written from its inputs, so the function can run again.
inline void applyWheelSuspension(WheelBodies& wheels, float mass, const CarSpec& spec, const CarPhysicsConstants& constants, const ModelTravel& modelTravel) {
  constexpr float kLeverRatio = 10.0f;
  constexpr float kHalf = 0.5f;
  const float damperRising = spec.damperRisingBase * constants.damperNumerator / constants.damperDivisor;
  const float damperFalling = spec.damperFallingBase * constants.damperNumerator / constants.damperDivisor;
  for (std::size_t i = 0; i < kWheelCount; ++i) {
    wheels[i].travelMax = modelTravel[i] + spec.wheelSize;
    wheels[i].damperRising = damperRising;
    wheels[i].leverRatio = kLeverRatio;
    wheels[i].damperFalling = damperFalling;
  }
  const float frontMountZ = wheels[0].mount.z;
  const float rearMountZ = wheels[2].mount.z;
  const float behindFront = -frontMountZ;
  const float wheelBase = behindFront + rearMountZ;
  float frontSpring = mass * rearMountZ;
  float rearSpring = mass * behindFront;
  frontSpring = frontSpring / wheelBase;
  rearSpring = rearSpring / wheelBase;
  frontSpring = frontSpring * constants.springNumerator;
  rearSpring = rearSpring * constants.springNumerator;
  frontSpring = frontSpring * kHalf;
  rearSpring = rearSpring * kHalf;
  frontSpring = frontSpring / spec.wheelSize;
  rearSpring = rearSpring / spec.wheelSize;
  for (std::size_t i = 0; i < kWheelCount; ++i) wheels[i].springRate = i < 2 ? frontSpring : rearSpring;
}

// The words of 0x2199E0 that are the car's body: the mass, the inertia (x, y and z; its w lane is left as it is), the two limits, the car's refs to the
// specification `specRef` names, to its handling record and to its engine data (`handlingOf` and `engineOf` give those refs: guest pointers in V1, indices
// in the loader), and the wheels' suspension (`applyWheelSuspension`, from the model's travel). The state half is `setCarPhysics`.
template <class HandlingOf, class EngineOf>
void applyBodyPhysics(CarBody& body, const CarSpec& spec, std::uint32_t specRef, const CarPhysicsConstants& constants, const ModelTravel& modelTravel,
                      HandlingOf&& handlingOf, EngineOf&& engineOf) {
  body.mass = spec.mass;
  body.inertia.x = constants.inertiaX;
  body.inertia.y = constants.inertiaYZ;
  body.inertia.z = constants.inertiaYZ;
  body.spec = specRef;
  const float limit = body.mass * constants.springNumerator;
  body.limitSide = limit;
  body.limitAlong = limit;
  body.handling = handlingOf(specRef);
  body.engineData = engineOf(specRef);
  applyWheelSuspension(body.wheels, body.mass, spec, constants, modelTravel);
}

// 0x219BA0: a player's car keeps the ref of its specification.
inline void keepPlayerSpec(CarBody& body, std::uint32_t specRef) { body.corneringTuning = specRef; }

// 0x219BA8: a computer-driven car keeps the ref of its specification, and in the races against named opponents (racesNamedOpponents) the two limits of its line-up entry (the float of the
// specification it also keeps is state: `startLaunch`). `limitsOf` gives the entry of the line-up table.
template <class LineUpOf>
void keepAiSpec(CarBody& body, std::uint32_t specRef, core::RaceMode raceMode, LineUpOf&& limitsOf) {
  body.launchTuning = specRef;
  if (racesNamedOpponents(raceMode)) {
    const LineUpLimits limits = limitsOf();
    body.catchUpLeadingLimit = limits.leading;
    body.catchUpTrailingLimit = limits.trailing;
  }
}

// What the loader knows of one car of a race.
struct CarBodyOrder {
  std::int32_t index;      // the car's number, which is its slot in the pool (`lineUp` lists the cars in pool order)
  std::int32_t carClass;   // the model number of the car's entry
  std::uint32_t specRef;   // the specification the car is built from (`specRef(index)` of the table of specifications)
};

namespace car_body_detail {

// What both kinds of car share (0x219588, the lowering of the creation and 0x2199E0): the geometry, the class, the lowered model's lift (`lowering`: the
// creation's word for this kind of car) and the physics of the specification the order names. The lowering comes before the physics, as in the creation: the
// physics does not read the lift.
inline CarBody makeBuiltBody(const CarBodyOrder& order, const CarModel& model, const CarSpec& spec, float lowering) {
  CarBody body{};
  const BuiltCar built = buildCarGeometry(model, kGameCarBuildConstants, order.index);
  applyBuiltBody(body, built);
  body.carClass = static_cast<std::uint32_t>(order.carClass);
  applyLowering(body, order.carClass, lowering);
  applyBodyPhysics(
      body, spec, order.specRef, kGameCarPhysicsConstants, modelTravel(built), [](std::uint32_t ref) { return specPartRef(ref, SpecPart::Handling); },
      [](std::uint32_t ref) { return specPartRef(ref, SpecPart::Engine); });
  return body;
}

}  // namespace car_body_detail

// The body of a human player's car (0x219FF8's words, the lowering included): `manual` is the player's choice of gearbox.
inline CarBody makePlayerBody(const CarBodyOrder& order, const CarModel& model, const CarSpec& spec, const CreationConstants& creation, std::uint32_t manual) {
  CarBody body = car_body_detail::makeBuiltBody(order, model, spec, creation.playerLowering);
  keepPlayerSpec(body, order.specRef);
  body.manual = manual;
  return body;
}

// The body of a computer-driven car (0x21A150's words, the lowering included). `limitsOf` is the line-up's entry of the car's class (called only in the modes that use it).
template <class LineUpOf>
CarBody makeComputerBody(const CarBodyOrder& order, const CarModel& model, const CarSpec& spec, const CreationConstants& creation, core::RaceMode raceMode,
                         LineUpOf&& limitsOf) {
  CarBody body = car_body_detail::makeBuiltBody(order, model, spec, creation.computerLowering);
  keepAiSpec(body, order.specRef, raceMode, limitsOf);
  return body;
}

// 0x21A7F0, the roles: a player's car gets variant (its place in its list) and player flag zero, a computer's variant its place in its list and flag one, and
// every car its number, its place in the list of all cars. The players are `playersOf(mode)`. `bodyAt(ref)` is the body of the car
// a ref names. A count beyond a list's room, or a ref of no car (0) in a list, stops the stage before it writes anything (ours).
template <CarsByRef BodyAt>
[[nodiscard]] bool assignRoles(const Race& race, core::RaceMode mode, BodyAt&& bodyAt) {
  const std::int32_t players = playersOf(mode);
  if (race.computerCount < 0 || race.computerCount > static_cast<std::int32_t>(std::size(race.computerList))) return false;
  if (race.carCount < 0 || race.carCount > static_cast<std::int32_t>(std::size(race.allCars))) return false;
  for (std::int32_t i = 0; i < players; ++i)
    if (race.playerList[static_cast<std::size_t>(i)] == 0) return false;
  for (std::int32_t i = 0; i < race.computerCount; ++i)
    if (race.computerList[static_cast<std::size_t>(i)] == 0) return false;
  for (std::int32_t i = 0; i < race.carCount; ++i)
    if (race.allCars[static_cast<std::size_t>(i)] == 0) return false;
  for (std::int32_t i = 0; i < players; ++i) {
    CarBody& body = bodyAt(race.playerList[static_cast<std::size_t>(i)]);
    body.variant = static_cast<std::uint32_t>(i);
    body.playerFlag = 0;
  }
  for (std::int32_t i = 0; i < race.computerCount; ++i) {
    CarBody& body = bodyAt(race.computerList[static_cast<std::size_t>(i)]);
    body.variant = static_cast<std::uint32_t>(i);
    body.playerFlag = 1;
  }
  for (std::int32_t i = 0; i < race.carCount; ++i) bodyAt(race.allCars[static_cast<std::size_t>(i)]).carNumber = static_cast<std::uint32_t>(i);
  return true;
}

}  // namespace kamata::sim
