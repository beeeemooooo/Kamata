#include "thunk.h"

#include "core/vec4.h"

namespace kamata::v1 {

// subtract(a, b): a0 = result, a1 = a, a2 = b.
void thunk_2ca450(Call& call) {
  const core::Vec4 a = call.readVec4(call.argument(1));
  const core::Vec4 b = call.readVec4(call.argument(2));
  call.writeVec4(call.argument(0), core::subtract(a, b));
}

}  // namespace kamata::v1
