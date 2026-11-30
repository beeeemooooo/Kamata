#pragma once
// 0x202708 over the records: the forces on the body of a car, in the order of the original (body_forces.h, slipstream.h, car_resistance.h,
// landing_state.h and body_torque.h have the arithmetic; the roles are assumed). The car's pull, the wheels' kept forces, the drag, the rolling
// resistance and the landing lift give an acceleration, the velocity advances by it, and the torque of the wheels and of the steering demand
// turns the angular rate. What lies outside the car and the work record is the constants of the data section and the world (the words of the race that
// nothing in the tree writes while this runs), a lookup of the table of surface numbers and a read-only view of the race's other cars; the one
// thing the step asks of the outside, the pad byte a landing sets, is returned (behaviour/simstate.md 7.2, 7.3.2).
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "core/vec4.h"
#include "sim/body_forces.h"
#include "sim/body_torque.h"
#include "sim/car_motion.h"
#include "sim/constants/body.h"
#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/car_resistance.h"
#include "sim/landing_state.h"
#include "sim/slipstream.h"
#include "sim/world.h"

namespace kamata::sim {

// What the slipstream reads of another car.
struct OtherCar {
  core::Vec4 position;
  float speed, heading;
};

// The byte of a player's pad record that a landing sets: `first` for the player's first car (the other bytes are for the other cars).
struct PadRequest {
  std::uint32_t player;
  bool first;
  std::uint8_t value;
};

// `others` is a read-only view of the race's cars:
//   carAhead(ref)    the car a `carsAhead` word names, or nothing for a null word
//   playerKey(i)     the word at +0x1F4 of the i-th car of the course's player list (i = 0, 1); the stage takes their difference
// It reads other cars while this car is a copy of its record: that is exact because the step writes none of the fields it reads (position,
// speed, heading, the key), and the two players may be this car itself. `surfaceNumber(index)` is the table of surface numbers (a lookup of
// SimData, 7.7).

namespace forces_detail {

// The velocity carried across the car's frames.
inline void carryVelocityAcross(Car& car) {
  const VelocityAcross across = velocityAcross(car.velocity, car.steerAngle, {car.frameRotation, car.toCar, car.fromCar, car.carMatrix});
  car.localVelocityInCar = across.across;
  if (across.turned) {
    car.velocity = *across.turned;
  }
}

inline core::Vec4 gatheredFrom(const Car& car, const CarBody& body, std::int32_t wheelsDown, bool withoutPull) {
  GatherInputs gather{};
  gather.pull = car.pull;
  gather.mass = body.mass;
  gather.wheelsDown = wheelsDown;
  gather.withoutPull = withoutPull;
  for (std::size_t index = 0; index < car.wheels.size(); ++index) gather.wheelForces[index] = car.wheels[index].spreadKept;
  gather.direction = car.direction;
  gather.sideForce = car.sideForce;
  gather.acrossSecond = car.fromCar;
  return gatheredAcceleration(gather);
}

// The strongest pull of the two cars ahead that the car lists, replaced by the boost for the player who is behind.
template <class Table, class Others>
float slipstreamOf(const Car& car, const CarBody& body, const BodyForcesConstants& constants, const World& world, Table table, Others& others) {
  float slipstream = 0.0f;
  for (std::size_t k = 0; k < 2; ++k) {
    const std::optional<OtherCar> other = others.carAhead(car.carsAhead[k]);
    if (!other) continue;
    const float term = slipstreamTerm(core::subtract(car.carPosition, other->position), other->speed, other->heading, constants.slipstream, world.slipstreamStrength, table);
    if (slipstream < term) slipstream = term;
  }
  if (body.playerFlag == 0 && world.rubberBand) {
    const std::int32_t playersGap = static_cast<std::int32_t>(others.playerKey(0) - others.playerKey(1));
    if (const std::optional<std::int32_t> behind = playerGapBehind(static_cast<std::int32_t>(body.variant), playersGap))
      if (const std::optional<float> boost = catchUpBoost(*behind, static_cast<std::int16_t>(car.movingAlong), static_cast<std::int32_t>(car.facingAlong),
                                                           static_cast<std::int32_t>(world.reverse), constants.catchUp))
        slipstream = *boost;
  }
  return slipstream;
}

// The drag along the last local velocity, and the rolling resistance with a wheel down, added to the acceleration.
template <class SurfaceNumber>
core::Vec4 withResistance(const Car& car, const CarBody& body, const BodyForcesConstants& constants, const World& world, std::int32_t wheelsDown, float slipstream,
                          SurfaceNumber&& surfaceNumber, core::Vec4 accel) {
  const float force = dragForce(slipstream, car.speed, constants.drag);
  accel = core::add(accel, dragDeceleration(core::normalize(car.localVelocity), force, body.mass));
  if (wheelsDown != 0) {
    std::array<std::int32_t, kWheelCount> kinds{};  // the surface kind under each wheel that is in contact, zero for the others
    for (std::size_t index = 0; index < kinds.size(); ++index) kinds[index] = car.wheels[index].atLimit != 0 ? car.wheels[index].contact : 0;
    const float rolling = rollingResistance(car.speed, kinds, surfaceNumber, world.gameMode, world.worldCount, car.localVelocity.z, constants.rolling);
    accel.z = accel.z + rolling;
  }
  accel.w = 0.0f;
  return accel;
}

// The landing state: the lift on the acceleration, the pad byte of the player and the wheels' addition.
inline std::optional<PadRequest> landing(Car& car, const CarBody& body, const BodyForcesConstants& constants, std::int32_t wheelsDown) {
  const LandingStep step = landingStep(static_cast<std::int16_t>(car.landingState), static_cast<std::int16_t>(car.landingCounter), wheelsDown);
  if (step.lifts) car.acceleration.y = car.acceleration.y + constants.landingLift;
  car.landingState = static_cast<std::uint16_t>(step.state);
  car.landingCounter = static_cast<std::uint16_t>(step.counter);
  if (step.wheelsAdd)
    for (Wheel& wheel : car.wheels)
      if (wheel.atLimit == 0) wheel.spreadKept.y = wheel.spreadKept.y + constants.landingWheelAdd;
  if (step.pad == 0) return std::nullopt;
  return PadRequest{body.variant, body.playerFlag == 0, static_cast<std::uint8_t>(step.pad)};
}

// The velocity from the acceleration over the time step, and the local velocity.
inline void integrateVelocity(Car& car, float timeStep) {
  car.lastVelocity = car.velocity;
  car.lastLocalVelocity = car.localVelocity;
  car.previousVelocity.w = 0.0f;
  car.wordUnderSideForce = 0;
  const Integrated integrated = integratedVelocity(car.velocity, car.acceleration, timeStep, car.frameRotation);
  car.velocity = integrated.velocity;
  car.localVelocity = integrated.local;
}

// The torque of the wheels and of what the change of velocity asks, rounded, and the angular rate it turns.
inline void turning(Car& car, const CarBody& body, const BodyForcesConstants& constants, const World& world, std::int32_t wheelsDown) {
  std::array<WheelLever, kWheelCount> levers{};
  for (std::size_t index = 0; index < levers.size(); ++index) levers[index] = {car.wheels[index].spreadInput, car.wheels[index].spreadKept};
  const SteeringDemand demand = steeringDemand(car.carPosition, car.positionBefore, car.previousVelocity, car.frameRotation, body.mass, world.timeStep, wheelsDown);
  car.previousVelocity = demand.moved;
  car.localChange = demand.localChange;
  const SteeringForce steering = steeringForce(demand.force.x, demand.force.z, static_cast<std::int32_t>(body.carClass), {body.limitSide, body.limitAlong});
  const core::Vec4 torque = withSteering(wheelTorque(levers), steering, car.wheels[0].spreadInput.y);
  car.bodyTorque = quantized(torque, constants.torqueFactor);
  const AngularStep angular = angularStep(car.angularRate, car.bodyTorque, body.inertia, car.againstEdge != 0, wheelsDown, constants.damping, world.timeStep);
  car.bodyAngularAcceleration = angular.acceleration;
  car.angularRate = angular.rate;
}

}  // namespace forces_detail

// The step: the pad byte a landing sets, if it sets one.
template <class Table, class SurfaceNumber, class Others>
std::optional<PadRequest> stepBodyForces(Car& car, const CarBody& body, bool withoutPull, const BodyForcesConstants& constants, const World& world, Table table,
                                         SurfaceNumber&& surfaceNumber, Others& others) {
  const std::int32_t wheelsDown = static_cast<std::int32_t>(car.wheelCounts.wheelsDown);
  forces_detail::carryVelocityAcross(car);
  core::Vec4 accel = forces_detail::gatheredFrom(car, body, wheelsDown, withoutPull);
  car.slipstream = forces_detail::slipstreamOf(car, body, constants, world, table, others);
  accel = forces_detail::withResistance(car, body, constants, world, wheelsDown, car.slipstream, surfaceNumber, accel);
  car.localAcceleration = accel;
  car.acceleration = core::transform(car.carMatrix, accel);
  const std::optional<PadRequest> pad = forces_detail::landing(car, body, constants, wheelsDown);
  forces_detail::integrateVelocity(car, world.timeStep);
  forces_detail::turning(car, body, constants, world, wheelsDown);
  car.sideForceKept = car.sideForce;
  car.sideForce = {};
  return pad;
}

}  // namespace kamata::sim
