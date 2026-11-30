#include "particle_record.h"

namespace kamata::v1 {

// The body's burst of particles for the car in a0 (particle_record.h).
void thunk_209568(Call& call) { throwBodyBurstFromCar(call, call.argument(0)); }

}  // namespace kamata::v1
