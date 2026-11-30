#include "core/trig.h"
#include "thunk.h"

namespace kamata::v1 {

// kernelCos(x = f12, y = f13); the result is returned in f0.
void thunk_2cdaa8(Call& call) { call.setFloatRegister(0, core::kernelCos(call.floatRegister(12), call.floatRegister(13))); }

}  // namespace kamata::v1
