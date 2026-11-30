#include "thunk.h"

#include "core/vec4.h"

namespace kamata::v1 {

// normalize(v): a0 = result, a1 = v.
void thunk_2ca2e0(Call& call) {
  const core::Vec4 v = call.readVec4(call.argument(1));
  call.writeVec4(call.argument(0), core::normalize(v));
}

}  // namespace kamata::v1
