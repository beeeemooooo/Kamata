#pragma once
// 0x20A270 over the road record: the cell of the course round the car's point (road_cell.h has the arithmetic and the roles). The record is the one
// of road_record.h and the search record of search_record.h, which share the block without a byte in common (the two node addresses it leaves
// are the search record's); its fields are the names the road lookup (road_under_stage.h) uses for the same words.
#include <cstdint>

#include "sim/road_cell.h"
#include "sim/constants/course.h"
#include "sim/road_record.h"
#include "sim/search_record.h"

namespace kamata::sim {

// The number of nodes is positive (the original breaks on zero). What the original does first: no cell yet, and the candidate is the start node. All it does when the ring has no nodes.
inline void startCellSearch(RoadRecord& road) {
  road.cellNode = -1;
  road.segmentCopy = road.segmentIn;
}

// `nodeAt(index)` reads a course node and `nodeRefOf(index)` gives the ref of one (the node number plus one in the state; the V1 thunk gives the guest address, the original's word). The height of the plane of the lane the search ends
// on is the result (`kNoHeight` when no cell holds the point). The ring has nodes (without, `startCellSearch` is all that is done).
template <class NodeAt, class NodeRefOf>
float stepCellSearch(RoadRecord& road, SearchRecord& search, const CellConstants& constants, std::int32_t nodeCount, NodeAt nodeAt, NodeRefOf nodeRefOf) {
  // The original first stores `startCellSearch`'s two words; both are written over below, so they are not stored again here.
  const CellSearch result = searchCell(road.segmentIn, nodeCount, road.view, constants.cellScale, constants.threshold, nodeAt);
  search.nodeRef = nodeRefOf(result.tried);
  road.segmentAfter = result.triedNext;
  search.nextRef = nodeRefOf(result.triedNext);
  const RoadNode near = nodeAt(result.tried), far = nodeAt(result.triedNext);
  road.laneStartOffsets = near.lanePoints[kFirstLanePoint].offset;
  road.laneEndOffsets = near.lanePoints[kLastLanePoint].offset;
  road.laneFarStartOffsets = far.lanePoints[kFirstLanePoint].offset;
  road.laneFarEndOffsets = far.lanePoints[kLastLanePoint].offset;
  road.laneStart = result.corners.world[0];
  road.laneEnd = result.corners.world[1];
  road.laneFarStart = result.corners.world[2];
  road.laneFarEnd = result.corners.world[3];
  road.seenStart = result.corners.seen[0];
  road.seenEnd = result.corners.seen[1];
  road.seenFarStart = result.corners.seen[2];
  road.seenFarEnd = result.corners.seen[3];
  road.segmentCopy = result.candidate;
  const std::int32_t cell = result.found ? result.candidate : -1;  // a negative candidate counts as none, as in the original
  road.cellNode = cell;
  if (cell < 0) return kNoHeight;
  // The original stores the found node and the one after it again, and reads the two nodes again: they are the ones last looked at (a cell is
  // found at the node the search stands at), so nothing here changes.
  const CellPlane plane = cellPlane(road.view, near, far, constants.laneScale);
  road.surfaceNormal = plane.worldNormal;
  return plane.height;
}

}  // namespace kamata::sim
