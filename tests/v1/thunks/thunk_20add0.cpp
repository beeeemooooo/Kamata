#include "course_globals.h"
#include "segment_record.h"
#include "sim/segment_locate.h"

namespace kamata::v1 {

// sim::locateSegment for the point (x = f12, z = f13); the segment is returned in v0. The only caller, 0x20ACE8, runs it inside sim::stepLocateCell,
// so this thunk is the function's binding in V0. The course's values are course_globals.h's (the ring size, which the original breaks on when it is
// zero; a negative count is not a course).
void thunk_20add0(Call& call) {
  const sim::LocateWorld world = globals::locateWorld(call);
  if (!globals::hasNodes(call, world.count)) return;
  call.setResult(sim::locateSegment(call.floatRegister(12), call.floatRegister(13), world.count, world.ceiling, world.constants,
                                    searchNodeReader(call)));
}

}  // namespace kamata::v1
