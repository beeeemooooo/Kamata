#include "sim/node_crossing.h"
#include "thunk.h"

namespace kamata::v1 {

// Whether a car has just gone past node a0: its two nodes a1 and a2 are within a quarter of the ring of it and on opposite sides in the
// course's direction a3 (sim::crossedNode); 1 or 0 in v0. The node count is the global at gp - 0x592C. The function also holds a second
// body at 0x2139D0 (it clears the race's globals and flushes the cache) that nothing calls: reaching it here is a violation.
void thunk_2138f0(Call& call) {
  if (call.entry() == 0x2139D0) {
    call.trap("0x2139D0 is not called by anything in the tree");
    return;
  }
  const bool crossed = sim::crossedNode(static_cast<std::int32_t>(call.argument(0)), static_cast<std::int32_t>(call.argument(1)),
                                        static_cast<std::int32_t>(call.argument(2)), call.argument(3) != 0, call.readS32(call.globalPointer() - 0x592C));
  call.setResult(crossed ? 1 : 0);
}

}  // namespace kamata::v1
