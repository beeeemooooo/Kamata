#include "core/vec4.h"
#include "thunk.h"

namespace kamata::v1 {

// core::squareRootOfMagnitude (vec4.h): f12 the value; the root in f0.
void thunk_2a3e78(Call& call) { call.setFloatRegister(0, core::squareRootOfMagnitude(call.floatRegister(12))); }

}  // namespace kamata::v1
