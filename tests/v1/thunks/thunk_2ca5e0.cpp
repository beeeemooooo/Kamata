#include "core/rotation.h"
#include "thunk.h"

namespace kamata::v1 {

// Rotate each row of the matrix at a1 about the z axis by f12 radians and store it in the matrix at a0, row by row (the two
// matrices are the same or do not overlap, which the original also requires).
void thunk_2ca5e0(Call& call) {
  call.writeMat4(call.argument(0), core::rotateRows(core::rotationZ(call.floatRegister(12)), call.readMat4(call.argument(1))));
}

}  // namespace kamata::v1
