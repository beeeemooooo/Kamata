#include "core/atan.h"
#include "thunk.h"

namespace kamata::v1 {

// core::arctangent(x = f12), the C library's atanf; the result is returned in f0.
void thunk_2caf40(Call& call) { call.setFloatRegister(0, core::arctangent(call.floatRegister(12))); }

}  // namespace kamata::v1
