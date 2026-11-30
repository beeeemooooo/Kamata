#include "thunk.h"

#include "core/vec4.h"

namespace kamata::v1 {

// scale(v, s): a0 = result, a1 = v, f12 = s.
void thunk_2ca480(Call& call) {
  const core::Vec4 v = call.readVec4(call.argument(1));
  call.writeVec4(call.argument(0), core::scale(v, call.floatRegister(12)));
}

}  // namespace kamata::v1
