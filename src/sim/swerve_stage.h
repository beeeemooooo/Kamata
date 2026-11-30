#pragma once
// 0x206898 over the car record: a computer-driven car plans a swerve (swerve.h has the arithmetic). The fields it reads and writes are named in
// docs/behaviour/car-fields.tsv: the swerve is the car's `excursion*` words (`excursionActive`, `excursionTarget`, `progress`, `duration`, `amount`) and the
// random stream is the car's own (`randomState`).
#include <cstdint>

#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/constants/driver.h"
#include "sim/swerve.h"
#include "sim/wheel.h"
#include "sim/world.h"

namespace kamata::sim {

// True when the planning would walk the course (the car is not swerving, all its wheels are down, it has a look-ahead and a speed above zero).
inline bool swervePlans(const Car& car, float lookAhead) {
  return 0.0f < lookAhead && car.excursionActive == 0 && allWheelsDown(static_cast<std::int32_t>(car.wheelCounts.wheelsDown)) && 0.0f < car.speed;
}

// `lookAheadOf(ref)` is the float at +8 of the record the car's `spec` names, `nodeLength(node)` and `nodeAngle(node)` read the course's node.
// The original takes break 7 on a course of no nodes when it plans (the walk divides by the count); the stage then returns false before it stores
// anything, and a caller that cannot go on stops too (simstate 7.4). It returns true otherwise.
template <class LookAheadOf, class NodeLength, class NodeAngle>
bool stepCarSwerve(Car& car, const CarBody& body, const SwerveConstants& constants, const World& world, LookAheadOf lookAheadOf, NodeLength nodeLength, NodeAngle nodeAngle) {
  const float lookAhead = lookAheadOf(body.spec);
  if (world.nodeCount == 0 && swervePlans(car, lookAhead)) return false;
  const SwerveState state{car.excursionActive != 0, static_cast<std::int32_t>(car.excursionTarget), car.progress, car.duration, car.amount, car.randomState};
  const SwerveInputs in{lookAhead,   static_cast<std::int32_t>(car.wheelCounts.wheelsDown), car.speed, static_cast<std::int32_t>(car.node), world.isReverse(),
                        world.nodeCount, constants.amountScale, constants.amountOffset, world.carDrawDivisor};
  const SwerveState out = planSwerve(state, in, nodeLength, nodeAngle);
  if (out.active && !state.active) car.excursionActive = 1;  // the original stores a 1, and only then
  car.excursionTarget = static_cast<std::uint32_t>(out.target);
  car.progress = out.elapsed;
  car.duration = out.duration;
  car.amount = out.amount;
  car.randomState = out.randomState;
  return true;
}

}  // namespace kamata::sim
