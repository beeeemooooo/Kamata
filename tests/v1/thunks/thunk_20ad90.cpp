#include "atan_table_record.h"
#include "road_map.h"
#include "search_io.h"
#include "sim/lookup_stage.h"

namespace kamata::v1 {

// sim::stepCourseLookUp on the road record and the search record at a0 (road_map.h, search_map.h; both lie over the same block and their maps share no byte): the segment of the point (the search of 0x20E8F0 run on the search record in flight by
// `runSegmentSearch`, not through the registry: it is a leaf that writes only its record), the view matrix of the point looking along the direction, and
// then 0x20E300 on the road record, which the original calls last and returns from (a tail call here: the records are stored, a0 is the block, and the
// height it leaves in f0 is this function's result). A point in no segment, or a course without nodes, ends the original in a loop that never ends or a
// break: the thunk traps and stores nothing.
void thunk_20ad90(Call& call) {
  RoadLookupInFlight road(call, call.argument(0));
  SearchInFlight search(call, call.argument(0));
  sim::stepCourseLookUp(
      road.record(), search.record(), atanTable(call), [&] { return runSegmentSearch(call, search.record()); },
      [&] {
        search.flush();
        road.flush();
        call.setArgument(0, road.address());
        call.tailCall(0x20E300);
        return TailCalled{};
      });
}

}  // namespace kamata::v1
