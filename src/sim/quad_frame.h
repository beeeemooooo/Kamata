#pragma once
// 0x20B270: the frame of a quad of the course made from four corner points: each corner is three 16-bit integers of a table, converted
// to floats, scaled and moved by an offset (the first two corners by one offset, the last two by another); the two edges between
// opposite corners and the unit normal of the quad follow. The integer to float conversion takes four words from memory, so the corner's
// fourth lane is whatever the word after the three scratch integers held. Ported from the instruction order; the roles are assumed.
// Pure function of values; where the values live is in tests/v1/thunks/thunk_20b270.cpp and docs/behaviour/fields-car.md.
#include <array>
#include <cstdint>

#include "core/vec4.h"

namespace kamata::sim {

struct QuadFrameInputs {
  std::array<std::array<std::int32_t, 3>, 4> corners;  // (`QuadCorners` of quad_frame_stage.h) the 16-bit integers of each corner, sign-extended
  std::int32_t fourthLane;                              // the stale word that is the integer vector's fourth lane
  core::Vec4 firstOffset, secondOffset;                 // added to corners 0 and 1, and to 2 and 3
  float scale;
};

struct QuadFrame {
  std::array<core::Vec4, 4> points;
  core::Vec4 firstEdge;   // corner 2 less corner 1
  core::Vec4 secondEdge;  // corner 3 less corner 0
  core::Vec4 normal;      // the unit vector across both edges
};

// The edges of a quad's points (corner 2 less corner 1, corner 3 less corner 0) and the unit normal across them.
struct QuadEdges {
  core::Vec4 firstEdge, secondEdge, normal;
};

inline QuadEdges quadEdges(const std::array<core::Vec4, 4>& points) {
  QuadEdges out{};
  out.firstEdge = core::subtract(points[2], points[1]);
  out.secondEdge = core::subtract(points[3], points[0]);
  out.normal = core::normalize(core::crossProduct(out.firstEdge, out.secondEdge));
  return out;
}

inline QuadFrame makeQuadFrame(const QuadFrameInputs& in) {
  QuadFrame out{};
  for (std::size_t i = 0; i < 4; ++i) {
    const core::Vec4 raw = core::fromIntegers(in.corners[i][0], in.corners[i][1], in.corners[i][2], in.fourthLane);
    out.points[i] = core::add(core::scale(raw, in.scale), i < 2 ? in.firstOffset : in.secondOffset);
  }
  const QuadEdges edges = quadEdges(out.points);
  out.firstEdge = edges.firstEdge;
  out.secondEdge = edges.secondEdge;
  out.normal = edges.normal;
  return out;
}

}  // namespace kamata::sim
