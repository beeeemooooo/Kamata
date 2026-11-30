#include "thunk.h"

#include "core/vec4.h"

namespace kamata::v1 {

// translated(matrix, t): a0 = result, a1 = matrix, a2 = t.
void thunk_2ca498(Call& call) {
  const core::Mat4 matrix = call.readMat4(call.argument(1));
  const core::Vec4 t = call.readVec4(call.argument(2));
  call.writeMat4(call.argument(0), core::translated(matrix, t));
}

}  // namespace kamata::v1
