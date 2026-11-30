#include "core/math_library.h"
#include "thunk.h"

namespace kamata::v1 {

// scalbn(x = f12, n = a0), the game's library `scalbnf`; the result is returned in f0. The original calls the sign copy (0x2CF558) in its
// overflow and underflow cases; the port does it in place.
void thunk_2ceec0(Call& call) {
  call.setFloatRegister(0, core::scaleByPowerOfTwo(call.floatRegister(12), static_cast<std::int32_t>(call.argument(0))));
}

}  // namespace kamata::v1
