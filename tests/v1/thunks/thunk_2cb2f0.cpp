#include "core/math_library.h"
#include "thunk.h"

namespace kamata::v1 {

// floor(x = f12), the game's library `floorf`; the result is returned in f0.
void thunk_2cb2f0(Call& call) { call.setFloatRegister(0, core::floorFloat(call.floatRegister(12))); }

}  // namespace kamata::v1
