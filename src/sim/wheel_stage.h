#pragma once
// The wheel code of the update tree over the wheel record: the suspension travel of one wheel (0x2084D0) and the spring and damper of one
// wheel (0x208A58) and of the four wheels of a car (0x208AC8). Each reads and writes the record's fields as the original does and calls the
// kernels (wheel_travel.h, spring_damper.h). Functions of the records they are given; nothing else is read or written.
#include <cstddef>

#include "core/vec4.h"
#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/spring_damper.h"
#include "sim/wheel_body_record.h"
#include "sim/wheel_record.h"
#include "sim/wheel_spread.h"
#include "sim/wheel_travel.h"

namespace kamata::sim {

// 0x2084D0: the travel of `wheel` for one tick of `dt`, with the wheel's body (its lever ratio, its travel limit and its mount), the car's matrix and its two
// counts.
inline void stepWheelTravel(Wheel& wheel, const WheelBody& body, CarWheelCounts& counts, const core::Mat4& carMatrix, float dt) {
  WheelSuspension& s = wheel.suspension;
  const WheelTravelState state{s.travel, s.velocity, s.travelRate};
  WheelTravelInputs in{};
  in.springForce = s.springForce;
  in.leverRatio = body.leverRatio;
  in.travelMax = body.travelMax;
  in.travelLimit = s.travelLimit;
  in.raiseValue = s.raiseValue;
  in.dt = dt;
  in.mount = body.mount;
  in.carMatrix = carMatrix;
  const WheelTravelResult r = updateWheelTravel(state, in);
  s.travelForce = r.force;
  s.velocity = r.state.velocity;
  s.travel = r.state.travel;
  s.previousTravel = r.previousTravel;
  s.lag = r.lag;
  s.travelRate = r.state.rate;
  s.travelRateChange = r.rateChange;
  wheel.atLimit = r.atLimit ? 1u : 0u;
  if (r.atLimit) counts.wheelsDown += 1u;
  if (r.floorHitAtLimit) counts.floorHits += 1u;
  wheel.anchor = r.anchor;
  wheel.anchorWorld = r.anchorWorld;
  wheel.mountWorld = r.mountWorld;
}

// 0x208A58: the spring and the damper of `wheel`, from its body's travel, spring rate and dampers.
inline void stepSpringDamper(Wheel& wheel, const WheelBody& body) {
  WheelSuspension& s = wheel.suspension;
  const SpringDamperForces forces = springDamper(body.travelMax, s.travel, body.springRate, s.travelRate, body.damperRising, body.damperFalling, wheel.atLimit);
  s.damperForce = forces.damper;
  s.springForce = forces.spring;
  s.totalForce = forces.total;
  if (forces.publishTotal) wheel.spreadKept.y = forces.total;  // the published total shares the kept force's y lane
}

// 0x208AC8: the spring and the damper of each of the four wheels of a car.
inline void stepCarSpringDampers(Wheels& wheels, const WheelBodies& bodies) {
  for (std::size_t i = 0; i < wheels.size(); ++i) stepSpringDamper(wheels[i], bodies[i]);
}

// 0x207F38: the direction the car keeps is spread over the four wheels (wheel_spread.h); the car gets the bearing and the incline, and each wheel its
// turned vector and forces. The words the original leaves in its work record are read by nothing and are not kept (behaviour/scratch-census.md).
template <class Table>
void stepSpreadOverWheels(Car& car, const CarBody& body, Table table) {
  SpreadInputs in{};
  in.direction = car.direction;
  in.factor = body.mass;
  for (std::size_t index = 0; index < car.wheels.size(); ++index) {
    const Wheel& wheel = car.wheels[index];
    in.wheelVectors[index] = wheel.spreadInput;
    in.touching[index] = wheel.atLimit != 0;
    in.frameTo[index] = wheel.frameTo;
    in.frameFrom[index] = wheel.frameFrom;
  }
  const WheelSpread spread = spreadOverWheels(in, table);
  car.bearing = spread.slope.bearing;
  car.incline = spread.slope.incline;
  for (std::size_t index = 0; index < car.wheels.size(); ++index) {
    const WheelForce& force = spread.forces[index];
    Wheel& wheel = car.wheels[index];
    wheel.spreadTurned = spread.turned[index];
    wheel.spreadForce = force.force;
    wheel.spreadSettled = force.settled;
    wheel.spreadKept = force.kept;
  }
}

}  // namespace kamata::sim
