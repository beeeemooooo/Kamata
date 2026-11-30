#include "road_map.h"
#include "search_map.h"
#include "sim/lookup_stage.h"

namespace kamata::v1 {

// sim::stepLookUpAt: the road record and the search record at the start of the scratchpad (0x70000000, an absolute address in the original; road_map.h,
// search_map.h) get the vector at a0 as the point, the word in a1 as the segment to start from and the direction (0, 1, 0, 1), and 0x20AD90 runs on them,
// which the original calls last and returns from (a tail call here).
void thunk_20ad40(Call& call) {
  constexpr std::uint32_t kRecord = 0x70000000u;
  RoadLookupInFlight road(call, kRecord);
  SearchInFlight search(call, kRecord);
  sim::stepLookUpAt(road.record(), search.record(), call.readVec4(call.argument(0)), static_cast<std::int32_t>(call.argument(1)), [&] {
    search.flush();
    road.flush();
    call.setArgument(0, kRecord);
    call.tailCall(0x20AD90);
    return TailCalled{};
  });
}

}  // namespace kamata::v1
