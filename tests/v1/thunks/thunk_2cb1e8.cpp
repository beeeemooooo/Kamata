#include "core/trig.h"
#include "thunk.h"

namespace kamata::v1 {

// cosine(x = f12); the result is returned in f0.
void thunk_2cb1e8(Call& call) { call.setFloatRegister(0, core::gameCos(call.floatRegister(12))); }

}  // namespace kamata::v1
