#include "core/math_library.h"
#include "thunk.h"

namespace kamata::v1 {

// isNan(f12); 1 or 0 is returned in v0.
void thunk_2cee98(Call& call) { call.setResult(core::isNan(call.floatRegister(12)) ? 1 : 0); }

}  // namespace kamata::v1
