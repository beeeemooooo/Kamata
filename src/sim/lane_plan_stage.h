#pragma once
// 0x205FE8 over the car record: the lane planning of a computer driver, once a tick. It clears the car's count of cars in the way and the hold flag, sets
// the two soonest values to the starting gap, runs the planners in the original's order (the avoidance 0x205798, the cars that would reach this one
// 0x204F90, the gap planner 0x205348 and, when it finds a gap, the pulse's set-up 0x204DB8 with 1, then the chase 0x205AF0, the catch-up 0x205E90 and the
// pulse target 0x205D38), and, when nothing holds the driver any more, starts the next target (pulse_restart.h has the decisions). The planners are the
// stage's callees (simstate 7.3.1), a member each named after the original, in the order called: they take the car the stage holds and the lookups of
// their own; the V1 thunk's adapters flush the car, call the registry and read it again. The fields are named in docs/behaviour/car-fields.tsv.
#include <bit>
#include <cstdint>
#include <optional>

#include "sim/car_record.h"
#include "sim/constants/driver.h"
#include "sim/pulse_restart.h"
#include "sim/world.h"

namespace kamata::sim {

// `Callees` has: `avoidance()`, `approachingCars()`, `gapPlanner()` (the gap's aim, none when there is none), `setUpPulse(kind)`, `chase()`, `catchUp()`
// and `pulseTarget()`.
template <class Callees>
void stepCarLanePlan(Car& car, const LanePlanGlobals& globals, const World& world, Callees&& callees) {
  car.carsInWay = 0;
  car.inWaySecond = globals.startingGap;
  car.inWayFirst = globals.startingGap;
  car.pulsePlanned = 0;
  callees.avoidance();
  callees.approachingCars();
  if (const std::optional<float> gap = callees.gapPlanner()) {
    car.pulseBlocked = 1;
    car.pulseSecondTarget = *gap;
    callees.setUpPulse(1);
  }
  callees.chase();
  callees.catchUp();
  callees.pulseTarget();
  const PulseRestartKind restart = pulseRestartKind(static_cast<std::int32_t>(car.pulsePlanned), car.pulseCooldown, car.pulseRemaining,
                                                    static_cast<std::int32_t>(car.pulseMode));
  if (restart == PulseRestartKind::None) return;
  car.pulseBlocked = 0;
  if (restart == PulseRestartKind::FromSetup) {
    callees.setUpPulse(0);
    return;
  }
  const PulseRestartTarget target = pulseRestartFromDraws(car.randomState, world.carDrawDivisor, globals.drawScale, car.pulseValue);
  car.randomState = target.randomState;
  car.pulseLengthWord = std::bit_cast<std::uint32_t>(kPulseFull);
  car.pulseRemaining = kPulseFull;
  car.pulseTarget = target.target;
  car.pulseRate = target.offset;
  car.pulseCooldown = target.hold;
}

}  // namespace kamata::sim
