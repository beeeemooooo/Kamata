#pragma once
// The course as the stages read it (docs/behaviour/simstate.md 9; setup-and-seed.md 3.1): a record for each node of the ring, in four parallel tables
// that the game keeps at four places (the start vectors with the lane points, the segment records, the lane table and the flag words). It is `SimData`:
// made by the loader from the disc (K2) and, before that, by the test from the oracle's snapshot (tests/v1/sim_data_load.h); nothing in the update
// tree writes it. The views below give each stage the type it asks for, so that no stage knows where a word of the course lives.
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/vec4.h"
#include "sim/course_aim.h"
#include "sim/lane.h"
#include "sim/look_ahead.h"
#include "sim/road_lane.h"
#include "sim/segment.h"
#include "sim/segment_search.h"
#include "sim/sim_fault.h"

namespace kamata::sim {

// A node's start vector and its six lane points (three signed halfword offsets and a flags halfword each): the game's record of 0x40 bytes.
struct CourseNode {
  core::Vec4 point;
  std::array<LanePointData, kLanePoints> lanePoints;
};

// The record of a node's segment (0x28 bytes): the length word the keys move by, the road's angle, the widths and rooms on each side, and the angle, the
// length and the taper the look-ahead steps by.
struct CourseSegment {
  std::int32_t lengthWord;
  float roadAngle;
  float leftWidth, rightWidth, leftRoom, rightRoom;
  float angle, length, taper;
};

// A node's lane record (0x20 bytes): the three halfword shifts the aim reads, the angle, the look-ahead's base and factor, the lane's centre and the room on each side.
struct CourseLane {
  std::array<std::int32_t, 3> shift;
  float angle, base, factor, center, left, right;
};

struct Course {
  std::int32_t ring = 0;  // the sum of the segments' length words: the ring the keys lap in
  std::vector<CourseNode> nodes;
  std::vector<CourseSegment> segments;
  std::vector<CourseLane> lanes;
  std::vector<std::uint32_t> flags;

  [[nodiscard]] std::int32_t count() const { return static_cast<std::int32_t>(nodes.size()); }
};

// The course's records as the stages' lookups take them. A node outside the course throws `SimFault` (the original reads whatever follows the table).
class CourseView {
 public:
  explicit CourseView(const Course& course) : course_(course) {}

  [[nodiscard]] std::int32_t count() const { return course_.count(); }
  [[nodiscard]] std::int32_t ring() const { return course_.ring; }

  [[nodiscard]] core::Vec4 start(std::int32_t node) const { return nodeAt(node).point; }
  [[nodiscard]] SearchNode searchNode(std::int32_t node) const {
    const CourseNode& n = nodeAt(node);
    return {n.point, n.lanePoints[kFirstLanePoint].offset, n.lanePoints[kLastLanePoint].offset};
  }
  [[nodiscard]] RoadNode roadNode(std::int32_t node) const {
    const CourseNode& n = nodeAt(node);
    return {n.point, n.lanePoints};
  }
  [[nodiscard]] SegmentRecord segmentRecord(std::int32_t node) const {
    const CourseSegment& s = segmentAt(node);
    return {s.angle, s.length, s.taper, s.leftWidth, s.rightWidth, s.leftRoom, s.rightRoom};
  }
  [[nodiscard]] std::int32_t lengthWord(std::int32_t node) const { return segmentAt(node).lengthWord; }
  [[nodiscard]] float roadAngle(std::int32_t node) const { return segmentAt(node).roadAngle; }
  [[nodiscard]] NodeRoom nodeRoom(std::int32_t node) const { return {segmentAt(node).leftRoom, segmentAt(node).rightRoom}; }
  [[nodiscard]] LaneEntry laneEntry(std::int32_t node) const {
    const CourseLane& l = laneAt(node);
    return {l.center, l.left, l.right};
  }
  [[nodiscard]] LaneShift laneShift(std::int32_t node) const {
    const CourseLane& l = laneAt(node);
    return {l.shift[0], l.shift[1], l.shift[2]};
  }
  [[nodiscard]] NodeRoom laneRoom(std::int32_t node) const { return {laneAt(node).left, laneAt(node).right}; }
  // What the segment frame asks of the course (segment_frame_stage.h): a segment's start, and the flags and the three offsets of one of the six entries of its node.
  [[nodiscard]] core::Vec4 startOf(std::int32_t node) const { return start(node); }
  [[nodiscard]] std::uint16_t markOf(std::int32_t node, std::uint32_t entry) const { return static_cast<std::uint16_t>(entryAt(node, entry).flags); }
  [[nodiscard]] std::array<std::int32_t, 3> cornerOf(std::int32_t node, std::uint32_t entry) const { return entryAt(node, entry).offset; }
  [[nodiscard]] float laneCenter(std::int32_t node) const { return laneAt(node).center; }
  [[nodiscard]] LaneStep laneStep(std::int32_t node) const {
    const CourseLane& l = laneAt(node);
    return {l.angle, l.base, l.factor, l.left, l.right};
  }
  [[nodiscard]] std::uint32_t flagWord(std::int32_t node) const { return in(course_.flags, node); }

 private:
  template <class T>
  [[nodiscard]] static const T& in(const std::vector<T>& table, std::int32_t node) {
    if (node < 0 || static_cast<std::size_t>(node) >= table.size()) throw SimFault("a node outside the course");
    return table[static_cast<std::size_t>(node)];
  }
  [[nodiscard]] const LanePointData& entryAt(std::int32_t node, std::uint32_t entry) const {
    const CourseNode& n = nodeAt(node);
    if (entry >= n.lanePoints.size()) throw SimFault("an entry outside the node");
    return n.lanePoints[entry];
  }
  [[nodiscard]] const CourseNode& nodeAt(std::int32_t node) const { return in(course_.nodes, node); }
  [[nodiscard]] const CourseSegment& segmentAt(std::int32_t node) const { return in(course_.segments, node); }
  [[nodiscard]] const CourseLane& laneAt(std::int32_t node) const { return in(course_.lanes, node); }

  const Course& course_;
};

}  // namespace kamata::sim
