#include "thunk.h"

#include "core/angle.h"

namespace kamata::v1 {

// angleDifference(a, b): f12 = a, f13 = b. The result is in f12, where the function computed it, and in f0, where callers
// read it.
void thunk_211c68(Call& call) {
  const float result = core::angleDifference(call.floatRegister(12), call.floatRegister(13));
  call.setFloatRegister(12, result);
  call.setFloatRegister(0, result);
}

}  // namespace kamata::v1
