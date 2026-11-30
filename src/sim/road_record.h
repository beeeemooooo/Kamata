#pragma once
// The two records the road lookup works on, which the original passes by address (the start of the work record, from 0x20AD40, or +0x280 of
// it, from 0x208308): the room record of 0x20BDC8 (where a point is along and across a segment) and the road record of 0x20E300 (the
// lane of the segment a car is in and the road under it, and the cell round the point: 0x20A270), which holds a room record. Where each member sits in the game's block is the field
// map in tests/v1/thunks/road_map.h.
#include <array>
#include <cstdint>

#include "core/vec4.h"

namespace kamata::sim {

// 0x20BDC8: `point` and `segment` are what it is asked, the rest what it leaves.
struct RoomRecord {
  core::Mat4 turn;                // the turn that puts the point in the segment's frame
  core::Vec4 difference;          // the point less the segment's start
  core::Vec4 start;               // the segment's start
  core::Vec4 local;               // the difference turned, with its x clamped
  core::Vec4 point;               // the point (an input)
  std::int32_t segment;           // the segment (an input)
  float localX, localZ;           // copies of two lanes of `local`
  float fraction;                 // along the segment over its length
  float acrossOverWidth;
  float acrossOverRoom;
  float alongFromStart;
  float room;                     // the segment's room on the side the z is on (the original uses the word as scratch for the length, then the
                                  // width, first)
};

// 0x20E300 and 0x20A270 (both: `view` and `segmentIn` are inputs; the point is the search record's, and so are the two node addresses they leave: the two
// maps lie over one block and share no byte); `direction` is the look-up's (0x20AD40, 0x20AD90). The cell search (0x20A270) leaves the outer lane
// points of the two nodes in the lane slots, their offsets as signed words, and the node whose cell holds the point; its start node is `segmentIn`.
struct RoadRecord {
  core::Mat4 view;                // the view matrix of the car's direction seen from its position
  core::Vec4 surfaceNormal;       // the lane quad's unit normal, in the world
  core::Vec4 direction;           // the direction the view looks along (State: 0x20AD40 puts it there, 0x20AD90 gives its w the horizontal length)
  std::int32_t segmentIn;         // the segment the car is in
  std::uint32_t surface;          // the kind of surface of the lane's start point at the near node
  core::Vec4 laneStart, laneEnd, laneFarStart, laneFarEnd;    // the lane's points at the near node and at the far node
  core::Vec4 seenStart, seenEnd, seenFarStart, seenFarEnd;    // through the view matrix
  std::array<std::int32_t, 3> laneStartOffsets, laneEndOffsets, laneFarStartOffsets, laneFarEndOffsets;  // the halfword offsets of the cell search's points, sign-extended (the fourth word of each is not written)
  core::Vec4 secondEdge, firstEdge;                           // the lane's quad before the view matrix
  core::Vec4 laneNormal;          // in view space
  core::Vec4 endSide;             // the cross product of the end side line (the weighted corner normal for the third lane)
  std::int32_t segmentCopy;       // the segment, copied (0x20A270: the candidate the cell search ends at)
  std::int32_t segmentAfter;      // the segment after it
  std::int32_t cellNode;          // the node whose cell holds the point, minus one when none does (0x20A270)
  RoomRecord room;                // asked of 0x20BDC8 for the third lane
};

}  // namespace kamata::sim
