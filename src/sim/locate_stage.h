#pragma once
// 0x20ACE8 over the road record: the cell search (0x20A270) for a position nobody knows the segment of. The original finds the segment nearest the
// position (0x20ADD0, which walks with 0x20AFB0: segment_locate.h has both), stores it as the segment to start from, makes the view matrix of the
// position looking along a direction (0x20ABC0, attitude.h) and ends in the cell search on the road record. The direction is a vector of the
// caller's, not of the record: the horizontal length the view leaves goes into its w, as in 0x20AD90. The two locate functions are only ever run by
// this one, so they have no stage of their own: the stage calls their kernels as lookups of the course (simstate.md 7.7).
#include <cstdint>
#include <type_traits>

#include "core/vec4.h"
#include "sim/attitude.h"
#include "sim/road_record.h"
#include "sim/segment_locate.h"

namespace kamata::sim {

// 0x20ACE8. `table` is the arctangent table, `nodeAt(index)` reads a search node of the course, and `cellSearch()` is 0x20A270 on the road record (and
// the search record beside it), which the original calls last and returns from: the stage returns what it returns. It is a parameter and not a call of
// `stepCellSearch`, because the cell search also needs the search record, which this stage does not hold (simstate.md 7.3.3: a callee that needs a record
// the parent does not hold stays a parameter). Running it through the callee also keeps the cell search's own glue in the comparison, as 0x20ACE8 is its
// only caller (a V1 adapter flushes the road record and tail-calls it; `sim::step` passes a lambda over `stepCellSearch`). `direction` is the caller's
// vector, taken by reference: the stage leaves the horizontal length in its w, and the caller stores it before the cell search runs.
template <class Table, class NodeAt, class CellSearch>
auto stepLocateCell(RoadRecord& road, core::Vec4& direction, const core::Vec4& position, const LocateWorld& world, Table table, NodeAt nodeAt,
                    CellSearch&& cellSearch) -> std::invoke_result_t<CellSearch> {
  road.segmentIn = locateSegment(position.x, position.z, world.count, world.ceiling, world.constants, nodeAt);
  const LookAt look = lookAtMatrix({direction.x, direction.y, direction.z, 0.0f}, position, table);
  direction.w = look.horizontal;
  road.view = look.matrix;
  return cellSearch();
}

}  // namespace kamata::sim
