#include "sim/course.h"
#include "thunk.h"

namespace kamata::v1 {

// Whether node a0 is on the ring between a2 and a1 (sim::nodeInRingRange), in v0. The node count is the global at gp - 0x592C.
void thunk_299108(Call& call) {
  call.setResult(sim::nodeInRingRange(static_cast<std::int32_t>(call.argument(0)), static_cast<std::int32_t>(call.argument(2)),
                                      static_cast<std::int32_t>(call.argument(1)), call.readS32(call.globalPointer() - 0x592C))
                     ? 1
                     : 0);
}

}  // namespace kamata::v1
