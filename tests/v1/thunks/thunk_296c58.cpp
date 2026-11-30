#include "sim/sound_space.h"
#include "thunk.h"

namespace kamata::v1 {

// sim::addPitchSteps (sound_space.h): a0 the pitch word, a1 the signed step; the pitch word in v0.
void thunk_296c58(Call& call) { call.setResult(sim::addPitchSteps(call.argument(0), static_cast<std::int32_t>(call.argument(1)))); }

}  // namespace kamata::v1
