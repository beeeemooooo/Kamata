#pragma once
// The segments of the course in guest memory (0x20BDC8 and 0x20BFB0): the start of segment i is the vector at 0x40 * i of the table the
// pointer at gp - 0x591C points at, and its record is 0x28 bytes at 0x28 * i of the table at gp - 0x5920: +0x18 the angle, +0x1C the
// length, +0x20 the taper, +0x8 and +0xC the widths, +0x10 and +0x14 the room on each side (the node records of thunk_204d20.cpp: the same table). The word at 0x01DBFCF0 is nonzero when the course runs reverse.
#include <array>

#include "course_layout.h"
#include "sim/road_lane.h"
#include "sim/segment.h"
#include "sim/segment_search.h"
#include "thunk.h"

namespace kamata::v1 {

inline std::uint32_t segmentRecordAddress(Call& call, std::uint32_t index) {
  return call.readU32(call.globalPointer() - 0x5920) + index * course_layout::segment::kStride;
}

inline sim::SegmentRecord readSegmentRecord(Call& call, std::uint32_t index) {
  using namespace course_layout::segment;
  const std::uint32_t at = segmentRecordAddress(call, index);
  return {call.readFloat(at + kAngle),     call.readFloat(at + kLength),    call.readFloat(at + kTaper),   call.readFloat(at + kLeftWidth),
          call.readFloat(at + kRightWidth), call.readFloat(at + kLeftRoom), call.readFloat(at + kRightRoom)};
}

// The first word of the record of a segment: the length that moves a car's key (0x20C358).
inline std::int32_t segmentLengthWord(Call& call, std::uint32_t index) { return call.readS32(segmentRecordAddress(call, index) + course_layout::segment::kLengthWord); }

// The road's angle at a node (0x203A80).
inline float segmentRoadAngle(Call& call, std::int32_t node) {
  return call.readFloat(segmentRecordAddress(call, static_cast<std::uint32_t>(node)) + course_layout::segment::kRoadAngle);
}

inline std::uint32_t segmentStartAddress(Call& call, std::uint32_t index) { return call.readU32(call.globalPointer() - 0x591C) + index * course_layout::node::kStride; }

// The segment's start as the course keeps it (the whole vector).
inline core::Vec4 segmentStart(Call& call, std::uint32_t index) { return call.readVec4(segmentStartAddress(call, index)); }

// A course node as the searches read it (0x20E8F0, 0x20ADD0, 0x20AFB0): its point and the two groups of three edge halfwords at +0x10 and +0x38.
inline std::array<std::int32_t, 3> readEdgeOffset(Call& call, std::uint32_t at) {
  return {static_cast<std::int16_t>(call.readU16(at)), static_cast<std::int16_t>(call.readU16(at + 2)), static_cast<std::int16_t>(call.readU16(at + 4))};
}
inline sim::SearchNode readSearchNode(Call& call, std::int32_t index) {
  const std::uint32_t at = segmentStartAddress(call, static_cast<std::uint32_t>(index));
  return sim::SearchNode{core::Vec4{call.readFloat(at), call.readFloat(at + 4), call.readFloat(at + 8), call.readFloat(at + 12)},
                         readEdgeOffset(call, at + 0x10), readEdgeOffset(call, at + 0x38)};
}

// The callable `SearchNode(std::int32_t)` the searches of sim/segment_search.h and sim/segment_locate.h take.
inline auto searchNodeReader(Call& call) {
  return [&call](std::int32_t index) { return readSearchNode(call, index); };
}

// The entries of a course node that run across the road: six of 8 bytes from +0x10, three halfword offsets and a fourth halfword of flags
// (0x20B270 calls them corners, 0x20B4F8 marked corners, 0x20E300 lane points; the segment search reads the first and the sixth as edge
// offsets).
inline constexpr std::uint32_t kNodeEntries = course_layout::node::kLanePoints;
inline constexpr std::uint32_t kNodeEntryStride = course_layout::node::kLanePointStride;
inline constexpr std::uint32_t kNodeEntryFlags = course_layout::node::kLanePointFlags;

inline std::uint32_t nodeEntryAddress(std::uint32_t nodeAddress, std::uint32_t k) { return nodeAddress + kNodeEntries + kNodeEntryStride * k; }

// The mark of entry `k` of a node (0x20B4F8): its flags halfword.
inline std::uint16_t cornerMark(Call& call, std::uint32_t nodeAddress, std::uint32_t k) { return call.readU16(nodeEntryAddress(nodeAddress, k) + kNodeEntryFlags); }

// A node as the lane search of 0x20E300 reads it (sim/road_lane.h).
inline sim::RoadNode readRoadNode(Call& call, std::uint32_t nodeAddress) {
  sim::RoadNode node{};
  node.point = call.readVec4(nodeAddress);
  for (std::uint32_t k = 0; k < sim::kLanePoints; ++k) {
    const std::uint32_t entry = nodeEntryAddress(nodeAddress, k);
    for (std::uint32_t lane = 0; lane < 3; ++lane) node.lanePoints[k].offset[lane] = static_cast<std::int16_t>(call.readU16(entry + 2 * lane));
    node.lanePoints[k].flags = static_cast<std::int16_t>(call.readU16(entry + kNodeEntryFlags));
  }
  return node;
}


// The word that says which way the course runs (its low half is also copied to a car by the autopilot, 0x211388).
inline constexpr std::uint32_t kCourseDirectionWord = 0x1DBFCF0;

inline bool courseRunsReverse(Call& call) { return call.readU32(kCourseDirectionWord) != 0; }

}  // namespace kamata::v1
