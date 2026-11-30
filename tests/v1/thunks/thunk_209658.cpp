#include "step_globals.h"
#include "particle_env.h"
#include "world_reader.h"
#include "sim/dump_timer_stage.h"

namespace kamata::v1 {

// sim::stepCarDumpTimer on the car in a0 (the field map: car_map.h). The class's number is the fifth word of its row of the table at
// 0x002E2490. Globals: gp - 0x7B64 the release point; the time step (gp - 0x590C) is the world's. When the step asks for particles it throws the body's burst
// (particle_env.h).
void thunk_209658(Call& call) {
  const std::uint32_t car = call.argument(0);
  CarInFlight f(call, car);
  FirstRandomInFlight random(call, car);
  ParticleSpawns particles(call, f, random, car);
  sim::stepCarDumpTimer(f.car(), f.body(), random.stream(), globals::dumpTimerConstants(call), globals::gameWorld(call),
                        [&](std::int32_t carClass) { return dumpClassValue(call, carClass); }, particles);
  f.flush();
  random.flush();
}

}  // namespace kamata::v1
