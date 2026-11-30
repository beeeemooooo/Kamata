#include "course_globals.h"
#include "segment_record.h"
#include "sim/segment_locate.h"

namespace kamata::v1 {

// sim::walkToSegment for the point at a0 (x at +0, z at +8), from the segment in a1, with at most a2 moves; the segment is returned in v0. 0x20ADD0
// runs it inside sim::locateSegment, so this thunk is the function's binding in V0; the course's values are course_globals.h's (as thunk_20add0).
void thunk_20afb0(Call& call) {
  const sim::LocateWorld world = globals::locateWorld(call);
  if (!globals::hasNodes(call, world.count)) return;
  const std::uint32_t point = call.argument(0);
  call.setResult(sim::walkToSegment(call.readFloat(point), call.readFloat(point + 8), static_cast<std::int32_t>(call.argument(1)),
                                    static_cast<std::int32_t>(call.argument(2)), world.count, world.constants,
                                    searchNodeReader(call)));
}

}  // namespace kamata::v1
