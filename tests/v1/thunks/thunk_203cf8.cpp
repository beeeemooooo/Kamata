#include "particle_env.h"
#include "player_globals.h"
#include "sim/wheel_particle_stage.h"

namespace kamata::v1 {

// sim::stepCarWheelParticles on the car in a0 (the field map: car_map.h): the wheels that ask get a particle each, in the order they ask
// (particle_env.h's sink; the particles draw from the first random stream). The two speed floors are player_globals.h's. The car is only read: the
// sink never writes it, so the final flush stores nothing (kept for uniformity with the other thunks of a car).
void thunk_203cf8(Call& call) {
  const std::uint32_t car = call.argument(0);
  CarInFlight f(call, car);
  FirstRandomInFlight random(call, car);
  ParticleSpawns particles(call, f, random, car);
  sim::stepCarWheelParticles(f.car(), f.body(), random.stream(), globals::wheelParticleFloors(call), particles);
  f.flush();
  random.flush();
}

}  // namespace kamata::v1
