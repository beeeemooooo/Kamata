#include "thunk.h"

#include "core/vec4.h"

namespace kamata::v1 {

// A vector copy: a0 = destination, a1 = source. The port is an assignment of core::Vec4.
void thunk_2ca4c8(Call& call) {
  const core::Vec4 source = call.readVec4(call.argument(1));
  call.writeVec4(call.argument(0), source);
}

}  // namespace kamata::v1
