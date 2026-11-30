#include "thunk.h"

#include "core/vec4.h"

namespace kamata::v1 {

// scale(v, s) as 0x2CA480: a0 = result, a1 = v, f12 = s. (The function also holds a vector-clearing body at 0x2A3BD8 that no direct or
// computed reference was found for, and no window enters.)
void thunk_2a3bc0(Call& call) {
  const core::Vec4 v = call.readVec4(call.argument(1));
  call.writeVec4(call.argument(0), core::scale(v, call.floatRegister(12)));
}

}  // namespace kamata::v1
