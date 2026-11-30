#pragma once
// 0x209658 over the records: the dump timer of a car (dump_timer.h has the arithmetic and the roles). When the step asks for particles the body
// throws its burst, which draws from the game's first random stream: the stage takes the stream by reference, and `particles` is the sink that
// owns the particle ring (`sim::step` passes the stage that does; a V1 thunk the adapter of tests/v1/thunks/particle_env.h, which runs the
// port's guest helper of particle_record.h, behaviour/simstate.md 7.3.2).
//   particles.throwBodyBurst(random)   the body's burst for the car's class (0x209568)
//   classValue(carClass)               the class's number of the game's table (a lookup of SimData)
#include <cstdint>

#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/constants/effects.h"
#include "sim/dump_timer.h"
#include "sim/random.h"
#include "sim/world.h"

namespace kamata::sim {

template <class ClassValue, class Particles>
void stepCarDumpTimer(Car& car, const CarBody& body, RandomStream& random, const DumpTimerConstants& constants, const World& world, ClassValue&& classValue, Particles& particles) {
  DumpTimerInputs in{};
  in.clutch = car.clutch;
  in.timer = car.dumpTimer;
  in.timeStep = world.timeStep;
  in.releaseBelow = constants.releaseBelow;
  in.classValue = classValue(static_cast<std::int32_t>(body.carClass));
  in.particlesAllowed = car.particlesAllowed != 0;
  const DumpTimerResult out = stepDumpTimer(in);
  car.dumpTimer = out.timer;
  car.dumpStrength = static_cast<std::uint32_t>(out.strength);
  if (out.throwParticles) particles.throwBodyBurst(random);
}

}  // namespace kamata::sim
