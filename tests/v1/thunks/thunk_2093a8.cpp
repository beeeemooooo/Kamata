#include "particle_record.h"

namespace kamata::v1 {

// spawnBodyParticle for the car in a0 and the spot in a1, negative for the mirrored one (particle_record.h). Its caller also gives
// it a float in f12, which the generated function does not read.
void thunk_2093a8(Call& call) { spawnBodyParticleOnCar(call, call.argument(0), static_cast<std::int32_t>(call.argument(1))); }

}  // namespace kamata::v1
