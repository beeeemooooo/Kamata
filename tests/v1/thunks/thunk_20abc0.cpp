#include "atan_table_record.h"
#include "sim/attitude.h"

namespace kamata::v1 {

// sim::lookAtMatrix (attitude.h) for the direction at a0 (three floats; the fourth gets the horizontal length), the position at a1 (a vector) and the
// matrix written at a2. The only callers in the tree are 0x20AD90 and 0x20ACE8, which run the kernel inside their stages, so this thunk is the
// function's binding in V0.
void thunk_20abc0(Call& call) {
  const std::uint32_t direction = call.argument(0);
  const core::Vec4 vector{call.readFloat(direction), call.readFloat(direction + 4), call.readFloat(direction + 8), 0.0f};
  const sim::LookAt out = sim::lookAtMatrix(vector, call.readVec4(call.argument(1)), atanTable(call));
  call.writeFloat(direction + 12, out.horizontal);
  call.writeMat4(call.argument(2), out.matrix);
}

}  // namespace kamata::v1
