#include "sim/course.h"
#include "thunk.h"

namespace kamata::v1 {

// ringDifference(index = a0, target = a1) on the ring of the global count at gp - 0x592C; the result is returned in v0.
void thunk_2138b0(Call& call) {
  const std::int32_t count = call.readS32(call.globalPointer() - 0x592C);
  call.setResult(sim::ringDifference(static_cast<std::int32_t>(call.argument(0)), static_cast<std::int32_t>(call.argument(1)), count));
}

}  // namespace kamata::v1
