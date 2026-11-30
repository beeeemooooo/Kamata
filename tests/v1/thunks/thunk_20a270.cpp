#include "course_globals.h"
#include "road_map.h"
#include "search_map.h"
#include "segment_record.h"
#include "sim/cell_stage.h"

namespace kamata::v1 {

// sim::stepCellSearch on the road record in a0 (road_map.h; the record is the one thunk_20e300.cpp has, the start of the work record: the only
// caller, 0x20ACE8, runs it there). In it: [0x00] the view matrix and [0xB0] the node to start from (copied to [0x1F8]) in; written: [0x200] the
// node whose cell holds the point (minus one when none of seven does), [0x1F8] the candidate the search ends at, [0x1F0] and [0x1F4] (the search record's) the addresses
// of the last node and the next one it looked at and [0x1FC] the next one's index, [0xE0] [0xF0] [0x100] [0x110] the outer lane points of the two
// nodes (the first and the sixth) and [0x120] [0x130] [0x140] [0x150] the same through the matrix, [0x160] [0x170] [0x180] [0x190] the halfword
// offsets of those points (three words each); and, with a cell found, [0x40] the unit normal of the quad of the lane the lane search ends on.
// The height of that lane's plane at the origin is returned in f0 (100.0 when there is none). The globals are course_globals.h's (the ring size,
// which the original breaks on when it is zero: it has stored the two words `startCellSearch` stores by then; the nodes, the scale of the outer
// points' offsets, the threshold of the search of the cells and the scale of the lane points' offsets; the lane search's threshold is zero). The
// original calls 0x2DC640 (the cache flush) last, which has no counterpart; it also leaves cross products and edges on its stack, which nothing
// reads.
void thunk_20a270(Call& call) {
  RoadInFlight road(call, call.argument(0));
  SearchInFlight search(call, call.argument(0));
  const std::int32_t count = globals::nodeCount(call);
  if (count == 0) {
    sim::startCellSearch(road.record());
    road.flush();
    call.trap("break 7: the course has no nodes");
    return;
  }
  const float height = sim::stepCellSearch(
      road.record(), search.record(), globals::cellConstants(call), count, [&](std::int32_t index) { return readRoadNode(call, segmentStartAddress(call, static_cast<std::uint32_t>(index))); },
      [&](std::int32_t index) { return segmentStartAddress(call, static_cast<std::uint32_t>(index)); });
  road.flush();
  search.flush();
  call.setFloatRegister(0, height);
}

}  // namespace kamata::v1
