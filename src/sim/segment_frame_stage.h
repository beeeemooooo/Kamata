#pragma once
// 0x20B4F8 over the records: the frame of the course segment a position is in (segment_frame.h has the arithmetic and the roles). The segment is found by
// the search of 0x20E8F0 on the search record, which the original runs on the work record at +0xB50; the quad is made by 0x20B270 (quad_frame_stage.h) from the
// corner entries of the segment's two end points, and this adds what is done with them. The frame record (segment_frame_record.h) is the caller's: at
// +0x880 of the work record for the contact with the edge (0x20B850, boundary_stage.h), at a block of its own for 0x200518.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "sim/course.h"
#include "sim/quad_frame_stage.h"
#include "sim/search_record.h"
#include "sim/segment_frame.h"
#include "sim/segment_frame_record.h"

namespace kamata::sim {

// The course's values the frame reads: the number of nodes (positive: the search breaks on zero) and the scale of the quad's corners.
struct FrameWorld {
  std::int32_t count;
  float quadScale;
};

// What the stage reads of the course (simstate.md 7.7), for the segment `segment` and its corner entry `entry`:
//   startOf(segment)           the segment's start point (the whole vector as the course keeps it)
//   markOf(segment, entry)     the flags halfword of the entry (the top bit marks a corner)
//   cornerOf(segment, entry)   the three halfword offsets of the entry, sign-extended
// The stage returns false when the search finds no segment (the original then loops for ever; what it stored before is kept, 7.4).
// `runSearch()` is the segment search on `search` (`stepSegmentSearch`; nothing when the point is in no segment).
template <class Course, class RunSearch, class Table>
[[nodiscard]] bool stepSegmentFrame(SegmentFrameRecord& frame, SearchRecord& search, const FrameWorld& world, Course&& course, RunSearch&& runSearch, Table table) {
  search.point = frame.position;
  search.segment = frame.segment;
  const std::optional<std::int32_t> found = runSearch();
  if (!found) return false;
  const std::int32_t next = segmentAfter(*found, world.count);
  frame.segmentFound = *found;
  frame.segmentNext = next;
  const core::Vec4 first = course.startOf(*found), second = course.startOf(next);
  frame.startFirst.x = first.x, frame.startFirst.y = first.y, frame.startFirst.z = first.z;
  frame.startSecond.x = second.x, frame.startSecond.y = second.y, frame.startSecond.z = second.z;

  const bool forward = frame.key < 0.0f;
  const std::int32_t base = firstWalkedCorner(forward);
  const auto marksAt = [&](std::int32_t segment) {
    std::array<std::uint16_t, kWalkedCorners> marks{};
    for (std::size_t i = 0; i < kWalkedCorners; ++i) marks[i] = course.markOf(segment, static_cast<std::uint32_t>(base) + static_cast<std::uint32_t>(i));
    return marks;
  };
  const CornerIndices corners = markedCorners(forward, marksAt(*found), marksAt(next), {frame.cornerFirst, frame.cornerSecond});
  frame.cornerFirst = corners.first;
  frame.cornerSecond = corners.second;

  QuadCorners quadCorners{};
  for (std::size_t corner = 0; corner < 4; ++corner) {
    const std::int32_t segment = corner / 2 == 0 ? *found : next;
    const std::uint32_t entry = static_cast<std::uint32_t>(corner / 2 == 0 ? frame.cornerFirst : frame.cornerSecond) + static_cast<std::uint32_t>(corner % 2);
    quadCorners[corner] = course.cornerOf(segment, entry);
  }
  const QuadFrame quad = stepQuadFrame(frame, quadCorners, world.quadScale);

  const SegmentFrame made = segmentFrame(forward, quad, frame.position, table);
  frame.point0 = made.points[0];
  frame.point1 = made.points[1];
  frame.point2 = made.points[2];
  frame.point3 = made.points[3];
  frame.widening = made.widening;
  frame.firstEdge = made.firstEdge;
  frame.secondEdge = made.secondEdge;
  (forward ? frame.normalForward : frame.normalBackward) = made.normal;
  frame.matrix = made.matrix;
  frame.anchor = made.anchor;
  (forward ? frame.depthForward : frame.depthBackward) = made.anchor.z;  // a float copy of the word; a changed denormal counts toward the allowance (7.4)
  return true;
}

}  // namespace kamata::sim
