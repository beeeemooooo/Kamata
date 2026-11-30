#include "core/math_library.h"
#include "thunk.h"

namespace kamata::v1 {

// core::absolute(f12); the result is returned in f0.
void thunk_2cb2d0(Call& call) { call.setFloatRegister(0, core::absolute(call.floatRegister(12))); }

}  // namespace kamata::v1
