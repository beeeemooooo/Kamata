#include "thunk.h"

#include "core/vec4.h"

namespace kamata::v1 {

// transform(matrix, vector): a0 = result, a1 = matrix, a2 = vector.
void thunk_2ca220(Call& call) {
  const core::Mat4 matrix = call.readMat4(call.argument(1));
  const core::Vec4 vector = call.readVec4(call.argument(2));
  call.writeVec4(call.argument(0), core::transform(matrix, vector));
}

}  // namespace kamata::v1
