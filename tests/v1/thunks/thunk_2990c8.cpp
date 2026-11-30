#include "sim/course.h"
#include "thunk.h"

namespace kamata::v1 {

// Swaps the nodes that a0 and a1 point at when the first is more than half the ring ahead of the second; the ring's node count is the
// global at gp - 0x592C.
void thunk_2990c8(Call& call) {
  const std::uint32_t first = call.argument(0), second = call.argument(1);
  const std::int32_t firstNode = call.readS32(first), secondNode = call.readS32(second);
  const sim::RingPair pair = sim::orderOnRing(firstNode, secondNode, call.readS32(call.globalPointer() - 0x592C));
  if (!pair.swapped) return;
  call.writeU32(first, static_cast<std::uint32_t>(pair.first));
  call.writeU32(second, static_cast<std::uint32_t>(pair.second));
}

}  // namespace kamata::v1
