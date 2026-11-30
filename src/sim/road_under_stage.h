#pragma once
// 0x20BDC8 and 0x20E300 over the records: where a point is along and across a segment of the course (segment.h has the arithmetic), and the lane of
// the segment a car is in with the road under it (road_lane.h). The records are in road_record.h.
#include <cstdint>

#include "sim/course.h"
#include "sim/road_lane.h"
#include "sim/road_record.h"
#include "sim/search_record.h"
#include "sim/segment.h"

namespace kamata::sim {

// 0x20BDC8. `startOf(segment)` is the segment's start (the vector as the course keeps it, with its fourth lane) and `recordOf(segment)` its record.
template <class StartOf, class RecordOf>
void stepSegmentRoom(RoomRecord& room, bool ascending, StartOf startOf, RecordOf recordOf) {
  const core::Vec4 start = startOf(room.segment);
  const SegmentCoordinates c = segmentCoordinates(start, room.point, recordOf(room.segment), ascending);
  room.start = start;
  room.difference = c.difference;
  room.turn = c.matrix;
  room.local = c.local;
  room.localX = c.local.x;
  room.localZ = c.local.z;
  room.fraction = c.fraction;
  room.acrossOverWidth = c.acrossOverWidth;
  room.acrossOverRoom = c.acrossOverRoom;
  room.alongFromStart = c.alongFromStart;
  room.room = c.room;
}

// 0x20E300. The point it is asked about, and the two node addresses it leaves, are in the search record `search`, which shares the block with the road record
// (the maps share no byte). `nodeRefOf(segment)` is the ref of a segment's node (stored in the search record) and `roadNodeAt(segment)` reads the node; `askRoom()` runs 0x20BDC8 on the
// record's room (the callee: the caller's adapter flushes the record before and reads it again after, simstate.md 7.3), asked only for the third
// lane. The result is the height of the road under the car.
template <class NodeRefOf, class RoadNodeAt, class AskRoom>
float stepRoadUnder(RoadRecord& road, SearchRecord& search, const RoadConstants& constants, std::int32_t nodeCount, NodeRefOf nodeRefOf, RoadNodeAt roadNodeAt, AskRoom askRoom) {
  road.segmentCopy = road.segmentIn;
  road.segmentAfter = nextNodeIndex(road.segmentIn, nodeCount);
  search.nodeRef = nodeRefOf(road.segmentIn);
  search.nextRef = nodeRefOf(road.segmentAfter);
  const auto room = [&] {
    road.room.point = search.point;
    road.room.segment = road.segmentIn;
    askRoom();  // the callee writes only the room record: `road.view` is not read after it
    return road.room.acrossOverRoom;
  };
  const RoadUnder out =
      roadUnder(road.view, roadNodeAt(road.segmentIn), roadNodeAt(road.segmentAfter), constants.scale, constants.threshold, room);
  const LaneSearch& lane = out.lane;
  road.laneStart = lane.start;
  road.laneEnd = lane.end;
  road.laneFarStart = lane.farStart;
  road.laneFarEnd = lane.farEnd;
  road.seenStart = lane.seenStart;
  road.seenEnd = lane.seenEnd;
  road.seenFarStart = lane.seenFarStart;
  road.seenFarEnd = lane.seenFarEnd;
  road.endSide = out.cornerNormal.value_or(lane.endSide);
  road.laneNormal = out.laneNormal;
  road.surface = out.surface;
  road.secondEdge = out.world.secondEdge;
  road.firstEdge = out.world.firstEdge;
  road.surfaceNormal = out.world.normal;
  return out.height;
}

}  // namespace kamata::sim
