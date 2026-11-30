#include "sim/sound_space.h"
#include "thunk.h"

namespace kamata::v1 {

// sim::closestOnSegment (sound_space.h): a0 and a1 the ends of the segment, a2 the point, a3 where the closest point goes (x, y, z), t0 where the fraction goes, t1 where the distance
// goes (each or 0); v0 is 1, or -1 for a segment with no length in the ground plane (nothing is written then).
void thunk_29a6a0(Call& call) {
  const core::Vec4 from = call.readVec4(call.argument(0)), to = call.readVec4(call.argument(1)), point = call.readVec4(call.argument(2));
  const auto closest = sim::closestOnSegment(from, to, point);
  if (!closest) {
    call.setResult(-1);
    return;
  }
  const std::uint32_t pointAt = call.argument(3), fractionAt = call.argument(4), distanceAt = call.argument(5);
  if (fractionAt != 0) call.writeFloat(fractionAt, closest->fraction);
  if (pointAt != 0) {
    call.writeFloat(pointAt, closest->x);
    call.writeFloat(pointAt + 4, closest->y);
    call.writeFloat(pointAt + 8, closest->z);
  }
  call.setResult(1);
  if (distanceAt != 0) call.writeFloat(distanceAt, closest->distance);
}

}  // namespace kamata::v1
