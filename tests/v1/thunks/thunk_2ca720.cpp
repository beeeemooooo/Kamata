#include "core/rotation.h"
#include "thunk.h"

namespace kamata::v1 {

// As thunk_2ca5e0, about the y axis.
void thunk_2ca720(Call& call) {
  call.writeMat4(call.argument(0), core::rotateRows(core::rotationY(call.floatRegister(12)), call.readMat4(call.argument(1))));
}

}  // namespace kamata::v1
