#pragma once
// 0x20E8F0: the segment of the course a point is in, searched from the car's last one. A segment runs from a node to the next; each node
// has two offsets of its edges (three halfwords each, times a scale), and the point is in the segment when the cross products of the
// point with the two edges, taken in y, are not over a threshold. When the point is not in the segment the search moves to another
// node: one forwards, two back, three forwards from there, and so on, which visits every node of the ring in `count - 1` moves. The
// original loops until it finds one, forever for a point that is in none; ours: this port gives up after those moves (and the reader
// only ever gets indices from 0 to `count - 1`). The vector unit's cross product is core::crossProduct (its products rounded one by
// one). The roles are assumed. Pure function of values; where the values live is in tests/v1/thunks/thunk_20e8f0.cpp and
// docs/behaviour/fields-car.md. `node` is the callable `SearchNode(std::int32_t)` that reads a node of the course.
#include <array>
#include <cstdint>

#include "core/vec4.h"
#include "sim/course.h"

namespace kamata::sim {

struct SearchNode {
  core::Vec4 point;
  std::array<std::int32_t, 3> edgeFirst, edgeSecond;  // the halfwords of the node's two edge offsets, signed
};

// The game's values the search reads: the scale of the edge offsets and the threshold. The node count (positive, the original traps on zero) is the course's.
struct SearchConstants {
  float scale, threshold;
};

struct SegmentSearch {
  bool found;
  std::int32_t node, next;    // the segment found: its node and the one after
  std::int32_t steps;         // how many times the search moved
  float crossFirst, crossSecond;  // the y of the two cross products of the last segment looked at
};

inline core::Vec4 edgeOffset(const std::array<std::int32_t, 3>& halves, float scale) {
  return core::scale(core::fromIntegers(halves[0], halves[1], halves[2], 0), scale);
}

// The y of the cross products of a point with the two end lines of the segment from `from` to `to` (0x20E8F0; 0x20AFB0 uses the same
// lines in the plane): the far end line, from the first to the second of the next node's edge offsets, and the near end line. Only the
// x and z of the vectors reach a y.
struct EndLineCrosses {
  float farLine, nearLine;
};

inline EndLineCrosses endLineCrosses(const SearchNode& from, const SearchNode& to, const core::Vec4& point, float scale) {
  const core::Vec4 along = core::subtract(to.point, from.point);
  const core::Vec4 seen = core::subtract(point, from.point);
  const core::Vec4 toFirst = core::add(edgeOffset(to.edgeFirst, scale), along);
  const core::Vec4 toSecond = core::add(edgeOffset(to.edgeSecond, scale), along);
  const core::Vec4 fromFirst = edgeOffset(from.edgeFirst, scale);
  const core::Vec4 fromSecond = edgeOffset(from.edgeSecond, scale);
  const core::Vec4 rightEdge = core::subtract(toSecond, toFirst);
  const core::Vec4 rightSeen = core::subtract(seen, toSecond);
  const core::Vec4 leftEdge = core::subtract(fromFirst, fromSecond);
  const core::Vec4 leftSeen = core::subtract(seen, fromFirst);
  return {core::crossProduct(rightEdge, rightSeen).y, core::crossProduct(leftEdge, leftSeen).y};
}

// `count` must be positive (the original traps on zero, as for nextNodeIndex).
template <class Reader>
SegmentSearch searchSegment(std::int32_t start, std::int32_t count, const core::Vec4& point, float scale, float threshold, Reader node) {
  SegmentSearch out{};
  out.node = start;
  const std::int32_t limit = count - 1;
  for (;;) {
    out.next = nextNodeIndex(out.node, count);
    const EndLineCrosses crosses = endLineCrosses(node(out.node), node(out.next), point, scale);
    out.crossFirst = crosses.farLine;
    out.crossSecond = crosses.nearLine;
    if (out.crossFirst <= threshold && out.crossSecond <= threshold) {
      out.found = true;
      return out;
    }
    if (out.steps >= limit) return out;
    ++out.steps;
    out.node = ringOffset(out.node, out.steps, (out.steps & 1) != 0, count);
  }
}

}  // namespace kamata::sim
