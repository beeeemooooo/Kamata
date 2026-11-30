#include "particle_record.h"

namespace kamata::v1 {

// spawnWheelParticle for the car in a0, its wheel in a1 and the burst flag (a 64-bit compare) in a2 (particle_record.h).
void thunk_209140(Call& call) { spawnWheelParticleOnCar(call, call.argument(0), call.argument(1), call.argument64(2) != 0); }

}  // namespace kamata::v1
