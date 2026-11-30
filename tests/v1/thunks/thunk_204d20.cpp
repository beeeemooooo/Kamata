#include "sim/lane.h"
#include "thunk.h"

namespace kamata::v1 {

// nodeFraction of the offset f12 at the course node a0: the nodes are 0x28 bytes each at the address in the global at gp - 0x5920,
// the room to the left at +0x10 and to the right at +0x14. The result is returned in f0.
void thunk_204d20(Call& call) {
  const std::uint32_t node = call.readU32(call.globalPointer() - 0x5920) + call.argument(0) * 0x28;
  call.setFloatRegister(0, sim::nodeFraction(call.floatRegister(12), call.readFloat(node + 0x10), call.readFloat(node + 0x14)));
}

}  // namespace kamata::v1
