#pragma once
// 0x205AF0 over the car record: when a computer-driven car starts a pulse toward the leader and when it holds or releases its brake counter
// (chase.h has the arithmetic). The fields it reads and writes are named in docs/behaviour/car-fields.tsv.
#include <cstdint>

#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/chase.h"
#include "sim/constants/driver.h"
#include "sim/pulse_stage.h"
#include "sim/world.h"

namespace kamata::sim {

// What the chase reads of another car (the leader; also the car it follows when that is the nearest behind). The stage stores neither member, so a leader that
// is the car itself reads what the copy holds, also after the first pulse (simstate 7.5; the set-up never stores the start value).
struct LeaderCar {
  float lateral, laneFraction;
};

// `leaderAt(pointer)` is the car a pointer names, and `laneAt(node)` the lane table's entry (a pulse toward another car never asks for it). Each pulse
// the result asks for aims at the start value of that car and is set up with kind 1 (pulse_stage.h).
template <class LaneAt, class LeaderAt>
void stepCarChase(Car& car, const CarBody& body, const ChaseConstants& constants, const World& world, LaneAt laneAt, LeaderAt leaderAt) {
  const LeaderCar leader = leaderAt(world.leader);
  ChaseInputs in{};
  in.raceMode = world.raceMode;
  in.pulsePlanned = car.pulsePlanned != 0;
  in.pulseBlocked = car.pulseBlocked != 0;
  in.opening = car.total;
  in.openingThreshold = constants.openingThreshold;
  in.closing = car.closing;
  in.carClass = static_cast<std::int32_t>(body.carClass);
  in.variant = static_cast<std::int32_t>(body.variant);
  in.followsLeader = car.carsBehind[0] == world.leader;
  in.distance = car.behindGaps[0];
  in.lateral = car.lateral;
  in.leaderLateral = leader.lateral;
  in.brakeCounter = static_cast<std::int32_t>(car.brakeCounter);
  in.speed = car.speed;
  in.nearSpeed = constants.nearSpeed;
  in.lap = static_cast<std::int32_t>(car.lap);
  in.lapThreshold = world.lapThreshold;
  in.place = static_cast<std::int32_t>(car.standing);
  const ChaseResult out = chase(in);
  if (out.firstPulse) {
    car.pulseSecondTarget = leader.laneFraction;
    setUpCarPulse(car, 1, world.timeStep, laneAt);
  }
  if (out.secondPulse) {
    car.pulseSecondTarget = leaderAt(car.carsBehind[0]).laneFraction;
    setUpCarPulse(car, 1, world.timeStep, laneAt);
  }
  if (out.setBrakeCounter) car.brakeCounter = static_cast<std::uint32_t>(out.brakeCounter);
}

}  // namespace kamata::sim
