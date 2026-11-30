#include "step_globals.h"
#include "particle_env.h"
#include "sim/pulse_target_stage.h"

namespace kamata::v1 {

// sim::stepCarPulseTarget on the car in a0 (the field map: car_map.h): it asks both rear wheels for a burst particle, or sets the pulse up with
// kind 1 (particle_env.h). Globals (floats): gp - 0x7CD0 and gp - 0x7CCC the latch thresholds, gp - 0x7CC8 and gp - 0x7CC4 the two targets.
void thunk_205d38(Call& call) {
  const std::uint32_t car = call.argument(0);
  CarInFlight f(call, car);
  FirstRandomInFlight random(call, car);
  ParticleSpawns particles(call, f, random, car);
  sim::stepCarPulseTarget(
      f.car(), f.body(), random.stream(),
      globals::pulseTargetSetup(call),
      particles, [&](int kind) { setUpPulseInFlight(call, f, random, car, kind); });
  f.flush();
  random.flush();
}

}  // namespace kamata::v1
