#pragma once
// The look-up of the course under a point, over the road record (road_record.h) and the search record (search_record.h): 0x20AD40 sets up the point, the
// segment to start from and the direction, and 0x20AD90 searches the segment the point is in, makes the view matrix of the point looking along the
// direction, and ends in the road under it (0x20E300, a callee that works on the road record and returns the height). The arithmetic is
// segment_search.h (through segment_stage.h) and attitude.h (lookAtMatrix); the roles of the fields are in docs/behaviour/fields-scratch.md. The
// records are the caller's: at the start of the work record for 0x20AD40, at +0x280 for the view of 0x208308 (behaviour/simstate.md 7.3.1 d).
//
// The two records lie over the same block in the original; their maps share no byte (the point and the two node addresses are the search record's), so the
// stage holds both without a stale copy (simstate.md 7.5).
//
// Both functions end in a call whose result they return (the original calls it last and returns from it), so a stage returns what its last callee
// returns, wrapped in an optional that is empty when the search found no segment: the original then loops for ever, and the stage stores nothing it
// would not have stored (7.4) and stops. A caller that cannot go on without the answer stops too (7.3.1 f).
#include <cstdint>
#include <optional>
#include <type_traits>

#include "sim/attitude.h"
#include "sim/road_record.h"
#include "sim/search_record.h"

namespace kamata::sim {

// 0x20AD90. `search()` is the segment search on `searchRecord` (`stepSegmentSearch`; nothing when the point is in no segment) and `roadUnder()` the callee
// 0x20E300 on the road and search records (`stepRoadUnder`, the stage of a converted callee that stays a parameter because both records are in flight, 7.3.3).
template <class Table, class Search, class RoadUnder>
auto stepCourseLookUp(RoadRecord& road, SearchRecord& searchRecord, Table table, Search&& search, RoadUnder&& roadUnder)
    -> std::optional<std::invoke_result_t<RoadUnder>> {
  const std::optional<std::int32_t> node = search();
  if (!node) return std::nullopt;
  road.segmentIn = *node;
  const LookAt look = lookAtMatrix({road.direction.x, road.direction.y, road.direction.z, 0.0f}, searchRecord.point, table);
  road.direction.w = look.horizontal;
  road.view = look.matrix;
  return roadUnder();
}

// 0x20AD40: the records get the position, the segment to start from and the direction straight up (0, 1, 0, 1), and the look-up runs on them.
// `lookUp()` is 0x20AD90.
template <class LookUp>
auto stepLookUpAt(RoadRecord& road, SearchRecord& searchRecord, const core::Vec4& position, std::int32_t node, LookUp&& lookUp) {
  searchRecord.point = position;
  searchRecord.segment = node;
  road.direction = {0.0f, 1.0f, 0.0f, 1.0f};
  return lookUp();
}

}  // namespace kamata::sim
