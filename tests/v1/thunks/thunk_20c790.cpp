#include "core/angle.h"
#include "sim/course.h"
#include "thunk.h"

namespace kamata::v1 {

// interpolateAngle between the angles of course node a0 and the node after it, t = f12; the result is returned in f0. The
// nodes are 0x28 bytes each at the address in the global at gp - 0x5920 (angle at +0x18), their number is the global at
// gp - 0x592C.
void thunk_20c790(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  const std::uint32_t nodes = call.readU32(gp - 0x5920);
  const std::int32_t count = static_cast<std::int32_t>(call.readU32(gp - 0x592C));
  if (count == 0) {
    call.trap("break 7: the course has no nodes");
    return;
  }
  const std::int32_t index = static_cast<std::int32_t>(call.argument(0));
  const float from = call.readFloat(nodes + static_cast<std::uint32_t>(index) * 0x28 + 0x18);
  const float to = call.readFloat(nodes + static_cast<std::uint32_t>(sim::nextNodeIndex(index, count)) * 0x28 + 0x18);
  call.setFloatRegister(0, core::interpolateAngle(from, to, call.floatRegister(12)));
}

}  // namespace kamata::v1
