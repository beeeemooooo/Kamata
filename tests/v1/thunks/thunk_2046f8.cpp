#include "sim/course.h"
#include "thunk.h"

namespace kamata::v1 {

// ringOffset(index = a0, offset = a1) on the ring of the global count at gp - 0x592C, forwards when the word at 0x01DBFCF0 is not
// zero; the result is returned in v0. The original traps (break 7) on a zero count.
void thunk_2046f8(Call& call) {
  const std::int32_t count = call.readS32(call.globalPointer() - 0x592C);
  if (count == 0) {
    call.trap("break 7: the course has no nodes");
    return;
  }
  call.setResult(sim::ringOffset(static_cast<std::int32_t>(call.argument(0)), static_cast<std::int32_t>(call.argument(1)),
                                 call.readU32(0x1DBFCF0) != 0, count));
}

}  // namespace kamata::v1
