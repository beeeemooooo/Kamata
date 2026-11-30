#pragma once
// 0x203CF8 over the car record: which wheels of the car ask for a wheel particle this tick (wheel_particles.h has the arithmetic and the roles), and
// the particle each asks for, in the order the original asks. Every particle draws from the game's first random stream, so the stage takes the
// stream by reference and `particles` is the sink that owns the particle ring (`sim::step` passes the stage that does; a V1 thunk the adapter of
// tests/v1/thunks/particle_env.h; simstate.md 7.3.2):
//   particles.spawnWheelParticle(wheel, burst, random)   a particle from a wheel of the car (0x209140)
// The sink writes the ring, its slot words and the stream and never the car, so the stage reads the car only.
#include <cstddef>
#include <cstdint>

#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/constants/effects.h"
#include "sim/random.h"
#include "sim/wheel_particles.h"

namespace kamata::sim {

template <class Particles>
void stepCarWheelParticles(const Car& car, const CarBody& body, RandomStream& random, const WheelParticleFloors& floors, Particles& particles) {
  WheelParticleAskInputs in{};
  in.speed = car.speed;
  in.firstSpeedFloor = floors.first;
  in.secondSpeedFloor = floors.second;
  for (std::size_t wheel = 0; wheel < static_cast<std::size_t>(kWheelCount); ++wheel) {
    in.contact[wheel] = car.wheels[wheel].contact;
    in.atLimit[wheel] = static_cast<std::int32_t>(car.wheels[wheel].atLimit);
  }
  in.variant = static_cast<std::int32_t>(body.playerFlag);
  in.pulseMode = static_cast<std::int32_t>(car.pulseMode);
  const WheelParticleAsks asks = askWheelParticles(in);
  for (std::int32_t i = 0; i < asks.count; ++i) particles.spawnWheelParticle(asks.wheels[static_cast<std::size_t>(i)], false, random);
}

}  // namespace kamata::sim
