#pragma once
// 0x205D38 over the records: the second target of the car's pulse (pulse_target.h has the arithmetic and the roles). It draws from the game's
// first random stream, which it takes by reference, and either asks both rear wheels for a burst particle or sets the pulse up:
//   particles.spawnWheelParticle(wheel, burst, random)   a particle from one of the car's wheels (0x209140)
//   setUpPulse(kind)                                     the car's pulse set up with a kind (0x204DB8): it works on the car and the stream
// `sim::step` passes the stages that own the particles and the pulse; a V1 thunk passes adapters that flush the car and the stream, run the port's
// guest helpers and reload them (behaviour/simstate.md 7.3.2).
#include <cstdint>

#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/constants/driver.h"
#include "sim/pulse_target.h"
#include "sim/random.h"
#include "sim/wheel.h"

namespace kamata::sim {

template <class Particles, class SetUpPulse>
void stepCarPulseTarget(Car& car, const CarBody& body, RandomStream& random, const PulseTargetSetup& setup, Particles& particles, SetUpPulse&& setUpPulse) {
  PulseTargetInputs in{};
  in.driverMode = static_cast<std::int32_t>(car.driverMode);
  in.planned = car.pulsePlanned != 0;
  in.blocked = car.pulseBlocked != 0;
  in.carClass = static_cast<std::int32_t>(body.carClass);
  in.variant = static_cast<std::int32_t>(body.variant);
  in.leftTurn = car.leftTurn;
  in.rightTurn = car.rightTurn;
  in.latch = static_cast<std::int32_t>(car.pulseLatch);
  in.latchOn = setup.latchOn;
  in.latchOff = setup.latchOff;
  in.targetFree = setup.targetFree;
  in.targetLatched = setup.targetLatched;
  in.random = random;
  const PulseTargetResult out = choosePulseTarget(in);
  random = out.random;
  switch (out.action) {
    case PulseTargetAction::None:
      break;
    case PulseTargetAction::SpawnBursts:
      particles.spawnWheelParticle(kFirstRearWheel, true, random);
      particles.spawnWheelParticle(kFirstRearWheel + 1, true, random);
      break;
    case PulseTargetAction::SetTarget:
      car.pulseLatch = static_cast<std::uint32_t>(out.latch);
      car.pulseSecondTarget = out.target;
      setUpPulse(1);
      break;
  }
}

}  // namespace kamata::sim
