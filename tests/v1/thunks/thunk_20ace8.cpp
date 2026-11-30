#include "atan_table_record.h"
#include "course_globals.h"
#include "road_map.h"
#include "segment_record.h"
#include "sim/locate_stage.h"

namespace kamata::v1 {

// sim::stepLocateCell on the road record at the start of the scratchpad (0x70000000, an absolute address in the original; road_map.h, the road lookup's
// map) for the position at a1 and the direction at a0 (a vector of the caller's, whose w gets the horizontal length): the segment the position is in
// ([0xB0], 0x20ADD0 with 0x20AFB0 run by the stage as kernels), the view matrix of the direction seen from the position at [0x00], then 0x20A270 on the
// record, which the original calls last and returns from (a tail call here, with the record stored first, so that its resume address reaches the
// dispatcher and the cell search's own thunk stays in the comparison). A course without nodes breaks in 0x20ADD0 before anything is stored.
void thunk_20ace8(Call& call) {
  constexpr std::uint32_t kRecord = 0x70000000u;
  const sim::LocateWorld world = globals::locateWorld(call);
  if (!globals::hasNodes(call, world.count)) return;
  const std::uint32_t directionAt = call.argument(0), positionAt = call.argument(1);
  // The caller's vector (written) and the position (read after the segment is stored) lie outside the record (simstate.md 7.5); the game passes a vector of
  // its stack.
  if (rangesOverlap(directionAt, 16, kRecord, road::kRoadBytes) || rangesOverlap(positionAt, 16, kRecord, road::kRoadBytes)) {
    call.trap("0x20ACE8: the direction or the position lies inside the record it fills");
    return;
  }
  RoadLookupInFlight road(call, kRecord);
  core::Vec4 direction = call.readVec4(directionAt);
  sim::stepLocateCell(
      road.record(), direction, call.readVec4(positionAt), world, atanTable(call), searchNodeReader(call), [&] {
        call.writeFloat(directionAt + 12, direction.w);
        road.flush();
        call.setArgument(0, kRecord);
        call.tailCall(0x20A270);
        return TailCalled{};
      });
}

}  // namespace kamata::v1
