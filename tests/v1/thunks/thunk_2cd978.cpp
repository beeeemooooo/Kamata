#include "core/square_root.h"
#include "thunk.h"

namespace kamata::v1 {

// squareRoot(f12), the game's fdlibm `__ieee754_sqrtf`; the result is returned in f0.
void thunk_2cd978(Call& call) { call.setFloatRegister(0, core::squareRoot(call.floatRegister(12))); }

}  // namespace kamata::v1
