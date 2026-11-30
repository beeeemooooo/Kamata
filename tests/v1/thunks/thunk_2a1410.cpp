#include "sim/sound_space.h"
#include "thunk.h"

namespace kamata::v1 {

// sim::levelCurve (sound_space.h): f12 the amount, a0 the limit; the result in v0.
void thunk_2a1410(Call& call) { call.setResult(sim::levelCurve(call.floatRegister(12), static_cast<std::int32_t>(call.argument(0)))); }

}  // namespace kamata::v1
