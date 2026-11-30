#include "core/trig.h"
#include "thunk.h"

namespace kamata::v1 {

// sine(x = f12); the result is returned in f0.
void thunk_2cb3d8(Call& call) { call.setFloatRegister(0, core::gameSin(call.floatRegister(12))); }

}  // namespace kamata::v1
