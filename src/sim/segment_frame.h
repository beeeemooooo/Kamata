#pragma once
// 0x20B4F8: the frame of the course segment a point is in (the segment's quad, widened by the quad's normal, and the view of its far
// side). The segment is found by the search of 0x20E8F0 (segment_search.h) and the quad is made by 0x20B270 (quad_frame.h); this adds
// what is done with them, in one of two mirror-image ways chosen by the sign of a value of the record (assumed: the direction the
// course is driven). Corners of the course points carry a mark (the top bit of a halfword); the walk over three corners keeps the
// index of the last marked one, for each of the segment's two end points. The quad's normal scaled by ten moves two of the four points
// (the second and fourth forwards, the first and third backwards; assumed to be the quad's far side), the edges between the points give a new normal, and a view matrix
// of that normal seen from the position moves the first point; its z is kept. The roles are assumed. Pure functions of values; where
// the values live is in tests/v1/thunks/thunk_20b4f8.cpp and docs/behaviour/fields-car.md. `table` is the callable
// `float(std::int32_t)` that reads the game's arctangent table (core/atan_table.h).
#include <array>
#include <cstdint>

#include "core/convert.h"
#include "core/vec4.h"
#include "sim/attitude.h"
#include "sim/quad_frame.h"

namespace kamata::sim {

inline constexpr std::uint16_t kCornerMarked = 0x8000;
inline constexpr std::size_t kWalkedCorners = 3;
inline constexpr float kQuadWidening = 10.0f;  // an immediate of the instructions

// The corner entry the mark walk of a direction starts at: 0 forwards, 3 backwards (it then runs 5, 4, 3).
inline constexpr std::int32_t firstWalkedCorner(bool forward) { return forward ? 0 : 3; }

struct CornerIndices {
  std::int32_t first, second;
};

// The index of the last marked corner in the walk of the three corners (`firstMarks[i]` is the mark halfword of corner `base + i` of the
// segment's first end point, `secondMarks` of its second): forwards (base 0) they are looked at in order 0, 1, 2; backwards (base 3) in
// order 5, 4, 3, and one is taken off both indices at the end, whether they were found or are `previous`.
inline CornerIndices markedCorners(bool forward, const std::array<std::uint16_t, kWalkedCorners>& firstMarks,
                                   const std::array<std::uint16_t, kWalkedCorners>& secondMarks, CornerIndices previous) {
  CornerIndices out = previous;
  for (std::size_t step = 0; step < kWalkedCorners; ++step) {
    const std::size_t i = forward ? step : kWalkedCorners - 1 - step;
    const std::int32_t corner = static_cast<std::int32_t>(i) + firstWalkedCorner(forward);
    if ((firstMarks[i] & kCornerMarked) != 0) out.first = corner;
    if ((secondMarks[i] & kCornerMarked) != 0) out.second = corner;
  }
  if (!forward) {
    out.first = core::subtractWrapped(out.first, 1);
    out.second = core::subtractWrapped(out.second, 1);
  }
  return out;
}

struct SegmentFrame {
  std::array<core::Vec4, 4> points;        // the quad's points, two of them moved; the first has its w set to 1
  core::Vec4 widening;                     // the quad's normal scaled by ten
  core::Vec4 firstEdge, secondEdge;        // corner 2 less corner 1 and corner 3 less corner 0 of the moved points (quad_frame.h)
  core::Vec4 normal;                       // the unit normal of the edges; its w is the horizontal length of the normal
  core::Mat4 matrix;                       // the view of the normal from the position
  core::Vec4 anchor;                       // the first point through the matrix (its z is kept by the record)
};

// `quad` is 0x20B270's quad (the points at +0x40 to +0x70 and the normal at +0xA0 of the record).
template <class Table>
SegmentFrame segmentFrame(bool forward, const QuadFrame& quad, const core::Vec4& position, Table table) {
  SegmentFrame out{};
  out.points = quad.points;
  out.widening = core::scale(quad.normal, kQuadWidening);
  if (forward) {
    out.points[1] = core::add(out.points[0], out.widening);
    out.points[3] = core::add(out.points[2], out.widening);
  } else {
    out.points[0] = core::add(out.points[1], out.widening);
    out.points[2] = core::add(out.points[3], out.widening);
  }
  const QuadEdges edges = quadEdges(out.points);
  out.firstEdge = edges.firstEdge;
  out.secondEdge = edges.secondEdge;
  out.normal = edges.normal;
  const LookAt look = lookAtMatrix(out.normal, position, table);
  out.normal.w = look.horizontal;
  out.matrix = look.matrix;
  out.points[0].w = 1.0f;
  out.anchor = core::transform(out.matrix, out.points[0]);
  return out;
}

}  // namespace kamata::sim
