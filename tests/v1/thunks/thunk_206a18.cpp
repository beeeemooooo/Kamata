#include "step_globals.h"
#include "particle_env.h"
#include "world_reader.h"
#include "sim/excursion_stage.h"

namespace kamata::v1 {

// sim::stepCarExcursion on the car in a0 (the field map: car_map.h), while its excursion is active. Globals: gp - 0x7C7C the speed floor; the world has the time step (gp - 0x590C),
// the node count (gp - 0x592C) and the reverse word at 0x01DBFCF0 (nonzero: the car drives up the node numbers). The rear wheels at their
// limit throw a wheel particle each (particle_env.h). The stage looks at the car's flag first, so an inactive excursion costs the read of the
// car record (recorded in BASELINES).
void thunk_206a18(Call& call) {
  const std::uint32_t car = call.argument(0);
  CarInFlight f(call, car);
  FirstRandomInFlight random(call, car);
  ParticleSpawns particles(call, f, random, car);
  sim::stepCarExcursion(f.car(), random.stream(),
                        globals::excursionConstants(call), globals::gameWorld(call), particles);
  f.flush();
  random.flush();
}

}  // namespace kamata::v1
