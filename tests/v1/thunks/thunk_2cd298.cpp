#include "core/atan.h"
#include "thunk.h"

namespace kamata::v1 {

// core::arctangent2Core(y = f12, x = f13), the core of the C library's atan2f; the result is returned in f0.
void thunk_2cd298(Call& call) { call.setFloatRegister(0, core::arctangent2Core(call.floatRegister(12), call.floatRegister(13))); }

}  // namespace kamata::v1
