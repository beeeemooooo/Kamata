#include "core/math_library.h"
#include "thunk.h"

namespace kamata::v1 {

// copysign(x = f12, y = f13), the game's library `copysignf`; the result is returned in f0. The generated function at this address is a
// blob that goes on after the `jr ra` with other functions (a run of exit routines); only the first twelve instructions are this one.
void thunk_2cf558(Call& call) { call.setFloatRegister(0, core::copySign(call.floatRegister(12), call.floatRegister(13))); }

}  // namespace kamata::v1
