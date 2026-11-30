#include "core/trig.h"
#include "thunk.h"

namespace kamata::v1 {

// kernelSin(x = f12, y = f13, iy = a0); the result is returned in f0.
void thunk_2ce4e0(Call& call) {
  call.setFloatRegister(0, core::kernelSin(call.floatRegister(12), call.floatRegister(13), static_cast<std::int32_t>(call.argument(0))));
}

}  // namespace kamata::v1
