#pragma once
// 0x20CA88: whether two cars' footprints overlap (assumed: each car has four points and a matrix that takes them into the world; the
// footprints are the quads they make, the points in the order 0, 1, 3, 2 round the quad). The points of both are put into the world and
// then, in this order: a point of the first quad inside the second gives 1; a point of the second inside the first gives 2 (the "inside"
// test is four cross products of the point with the quad's edges, taken in y, none under the threshold of the car whose point it is);
// then the third and fourth points of each quad are swapped, so that the points run round the quad, and an edge of the first crossing an
// edge of the second gives 3 (the two end points of the one edge on opposite sides of the line of the other, both ways round); else 0.
// The words the original leaves behind in its work record (the world points, the last edge, offset and cross products) are read by nothing
// (behaviour/scratch-census.md) and are not kept. The roles are assumed. Pure function of values; the stage that fills it from two cars is
// stepQuadOverlap (contact_stage.h).
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "core/vec4.h"

namespace kamata::sim {

inline constexpr std::size_t kFootprintPoints = 4;

using Footprint = std::array<core::Vec4, kFootprintPoints>;

enum class Overlap : std::int32_t { None = 0, CornerOfFirst = 1, CornerOfSecond = 2, EdgesCross = 3 };

struct OverlapThresholds {
  float cornerOfFirst;   // a cross product under it puts the point of the first quad outside
  float cornerOfSecond;  // and for a point of the second
  float edgeSide;        // the lowest second cross product that counts as being on the same side as a first one that is not negative (-0.0)
};

// Whether the two end points of an edge are on one side of a line, by their cross products with it: the first at least zero and the
// second at least `edgeSide`, or the first negative and the second under zero (a NaN first goes the second way).
inline bool endpointsOnOneSide(float first, float second, float edgeSide) { return 0.0f <= first ? edgeSide <= second : second < 0.0f; }

namespace quad_overlap_detail {

inline Footprint intoWorld(const core::Mat4& matrix, const Footprint& local) {
  Footprint world{};
  for (std::size_t i = 0; i < kFootprintPoints; ++i) world[i] = core::transform(matrix, local[i]);
  return world;
}

// The cross product of the edge from `b` to `a` with the offset of `x` from `a`.
inline core::Vec4 cross(const core::Vec4& a, const core::Vec4& b, const core::Vec4& x) { return core::crossProduct(core::subtract(a, b), core::subtract(x, a)); }

// Whether `point` is inside the quad `q`: the four sides (q1 - q0 and the point from q1, q2 - q3 from q2, q0 - q2 from q0, q3 - q1 from
// q3), none of whose cross products in y is under `threshold`; the second pair only when the first passes.
inline bool inside(const core::Vec4& point, const Footprint& q, float threshold) {
  const core::Vec4 crossFirst = cross(q[1], q[0], point), crossSecond = cross(q[2], q[3], point);
  if (crossFirst.y < threshold || crossSecond.y < threshold) return false;
  const core::Vec4 crossThird = cross(q[0], q[2], point), crossFourth = cross(q[3], q[1], point);
  return !(crossThird.y < threshold || crossFourth.y < threshold);
}

// Whether an edge of the first quad and an edge of the second cross (both ways round).
inline bool edgesCross(const Footprint& a, const Footprint& b, float edgeSide) {
  for (std::size_t i = 0; i < kFootprintPoints; ++i) {
    const core::Vec4& from = a[i];
    const core::Vec4& to = a[(i + 1) % kFootprintPoints];
    for (std::size_t j = 0; j < kFootprintPoints; ++j) {
      const core::Vec4& start = b[j];
      const core::Vec4& end = b[(j + 1) % kFootprintPoints];
      const core::Vec4 crossFirst = cross(from, to, end), crossSecond = cross(from, to, start);
      if (endpointsOnOneSide(crossFirst.y, crossSecond.y, edgeSide)) continue;
      const core::Vec4 crossThird = cross(start, end, to), crossFourth = cross(start, end, from);
      if (!endpointsOnOneSide(crossThird.y, crossFourth.y, edgeSide)) return true;
    }
  }
  return false;
}

}  // namespace quad_overlap_detail

inline Overlap quadOverlap(const core::Mat4& firstMatrix, const Footprint& firstLocal, const core::Mat4& secondMatrix, const Footprint& secondLocal,
                           const OverlapThresholds& thresholds) {
  using namespace quad_overlap_detail;
  Footprint first = intoWorld(firstMatrix, firstLocal);
  Footprint second = intoWorld(secondMatrix, secondLocal);
  for (const core::Vec4& point : first)
    if (inside(point, second, thresholds.cornerOfFirst)) return Overlap::CornerOfFirst;
  for (const core::Vec4& point : second)
    if (inside(point, first, thresholds.cornerOfSecond)) return Overlap::CornerOfSecond;
  std::swap(first[2], first[3]);
  std::swap(second[2], second[3]);
  return edgesCross(first, second, thresholds.edgeSide) ? Overlap::EdgesCross : Overlap::None;
}

}  // namespace kamata::sim
