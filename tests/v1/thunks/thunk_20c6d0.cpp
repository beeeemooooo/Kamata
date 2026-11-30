#include "sim/course.h"
#include "thunk.h"

namespace kamata::v1 {

// interpolateCoursePoint between the point of course node a0 and the node after it, t = f12; the result goes to the vector at a1.
// The points are 0x40 bytes each, x y z at +0, at the address in the global at gp - 0x591C; their number is the global at
// gp - 0x592C. The original traps (break 7) on a zero count.
void thunk_20c6d0(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  const std::uint32_t points = call.readU32(gp - 0x591C);
  const std::int32_t count = call.readS32(gp - 0x592C);
  if (count == 0) {
    call.trap("break 7: the course has no nodes");
    return;
  }
  const std::int32_t index = static_cast<std::int32_t>(call.argument(0));
  const auto point = [&](std::int32_t node) {
    const std::uint32_t at = points + static_cast<std::uint32_t>(node) * 0x40;
    return core::Vec4{call.readFloat(at), call.readFloat(at + 4), call.readFloat(at + 8), 0.0f};
  };
  call.writeVec4(call.argument(1),
                 sim::interpolateCoursePoint(point(index), point(sim::nextNodeIndex(index, count)), call.floatRegister(12)));
}

}  // namespace kamata::v1
