#include "thunk.h"

#include "core/vec4.h"

namespace kamata::v1 {

// offsetPoint(point, offset): a0 = result, a1 = point, a2 = offset.
void thunk_2a38f8(Call& call) {
  const core::Vec4 point = call.readVec4(call.argument(1));
  const core::Vec4 offset = call.readVec4(call.argument(2));
  call.writeVec4(call.argument(0), core::offsetPoint(point, offset));
}

}  // namespace kamata::v1
