#include <bit>

#include "core/double_math.h"
#include "thunk.h"

namespace kamata::v1 {

// narrow(a0): a double as a float, returned in f0.
void thunk_2d1a70(Call& call) { call.setFloatRegister(0, core::narrow(std::bit_cast<double>(call.argument64(0)))); }

}  // namespace kamata::v1
