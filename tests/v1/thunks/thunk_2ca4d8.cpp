#include "thunk.h"

#include "core/vec4.h"

namespace kamata::v1 {

// A matrix copy: a0 = destination, a1 = source. The port is an assignment of core::Mat4.
void thunk_2ca4d8(Call& call) {
  const core::Mat4 source = call.readMat4(call.argument(1));
  call.writeMat4(call.argument(0), source);
}

}  // namespace kamata::v1
