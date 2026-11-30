#include "sim/lane.h"
#include "thunk.h"

namespace kamata::v1 {

// lanePosition of x = f12 in the lane a0 of the table whose address is the word at 0x01DC0058: 0x20 bytes each, the centre at
// +0x14, the room to the left at +0x18 and to the right at +0x1C. The result is returned in f0.
void thunk_204c68(Call& call) {
  const std::uint32_t lane = call.readU32(0x1DC0058) + (call.argument(0) << 5);
  call.setFloatRegister(0, sim::lanePosition(call.floatRegister(12), call.readFloat(lane + 0x14), call.readFloat(lane + 0x18),
                                             call.readFloat(lane + 0x1C)));
}

}  // namespace kamata::v1
