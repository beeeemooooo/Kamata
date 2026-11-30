#pragma once
// Finding the segment of the course a point is nearest to, in the plane (x and z), without a start: 0x20ADD0 narrows the whole ring down
// to a short stretch around the nearest node (64 samples spread over the ring, then halving the stretch around the best of them until
// it is under 20 nodes wide) and 0x20AFB0 walks from there, node by node as the search of 0x20E8F0 does (one forwards, two back, three
// forwards, ...), to the first segment the point is inside: both cross products of the point with the two end lines of the segment
// (the lines of endLineCrosses in segment_search.h) have the opposite sign to the ones 0x20E8F0 accepts and reach the threshold. It
// gives up after a number of moves and returns where it started. The roles are assumed. Pure functions of values; where the values
// live is in tests/v1/thunks/thunk_20add0.cpp, thunk_20afb0.cpp and course_globals.h (`locateWorld`); sim/locate_stage.h runs both. `node` is the callable
// `SearchNode(std::int32_t)` of segment_search.h; `count` must be positive. The walk asks `node` for indices below 0 when `count` is not
// larger than the moves it is allowed (the original reads before the table then); a course has far more nodes than the walk's 30 moves.
#include <array>
#include <cstdint>

#include "core/convert.h"
#include "core/vec4.h"
#include "sim/constants/course.h"
#include "sim/course.h"
#include "sim/segment_search.h"

namespace kamata::sim {

// The course's values the locate functions read: the number of nodes (positive: a negative count is not a course, and the original breaks on zero before
// it stores anything), the largest float the nearest sample must beat (0x20ADD0 only) and the scale and threshold of the walk.
struct LocateWorld {
  std::int32_t count;
  float ceiling;
  LocateConstants constants;
};

namespace segment_locate_detail {

inline constexpr std::int32_t kCoarseSamples = 64;
inline constexpr std::int32_t kFineStretch = 20;  // the halving stops when the stretch is narrower than this
inline constexpr std::int32_t kWalkLimit = 30;    // the moves 0x20ADD0 allows 0x20AFB0

inline float squaredDistance(const SearchNode& node, float x, float z) {
  const float dx = node.point.x - x;
  const float dz = node.point.z - z;
  return dx * dx + dz * dz;
}

// The nearest to the point of `kCoarseSamples` equally spaced nodes (from half a step in), or node 0 when none is nearer than `ceiling`.
template <class Reader>
std::int32_t nearestSample(float x, float z, std::int32_t count, float ceiling, Reader node) {
  const std::int32_t step = count / kCoarseSamples;
  std::int32_t sample = step / 2;
  std::int32_t nearest = 0;
  float best = ceiling;
  for (std::int32_t left = kCoarseSamples; left > 0; --left) {
    const float distance = squaredDistance(node(sample), x, z);
    if (distance < best) {
      best = distance;
      nearest = sample;
    }
    sample = core::addWrapped(sample, step);
  }
  return nearest;
}

// Halves the stretch of `halfStep` nodes each side of `center` (kept on the ring and not below 0) until it is under `kFineStretch`
// wide, each time keeping the half whose point a quarter in from its end is nearer; gives the last such point.
template <class Reader>
std::int32_t narrowToNearest(float x, float z, std::int32_t center, std::int32_t halfStep, std::int32_t count, Reader node) {
  const auto onRing = [count](std::int32_t index) {
    const std::int32_t wrapped = index % count;
    return wrapped < 0 ? 0 : wrapped;
  };
  std::int32_t high = onRing(core::addWrapped(center, halfStep));
  std::int32_t low = onRing(core::subtractWrapped(center, halfStep));
  std::int32_t nearer;
  do {
    const std::int32_t quarter = core::subtractWrapped(high, low) >> 2;
    const std::int32_t first = core::addWrapped(low, quarter);
    const std::int32_t second = core::subtractWrapped(high, quarter);
    const std::int32_t middle = core::addWrapped(low, high) >> 1;
    if (squaredDistance(node(first), x, z) <= squaredDistance(node(second), x, z)) {
      nearer = first;
      high = middle;
    } else {
      nearer = second;
      low = middle;
    }
  } while (!(core::subtractWrapped(high, low) < kFineStretch));
  return nearer;
}

}  // namespace segment_locate_detail

// The fewest nodes a ring may have for the locate functions: the walk makes up to `kWalkLimit` moves and asks for nodes before the table when the ring is not larger (see above).
inline constexpr std::int32_t kLocateMinNodes = segment_locate_detail::kWalkLimit + 1;

// 0x20AFB0: from `start`, the first segment (visiting `start`, then one forwards, two back, three forwards, ...) of the ring of `count`
// that the point (x, z) is inside, or `start` itself when `limit` moves were not enough.
template <class Reader>
std::int32_t walkToSegment(float x, float z, std::int32_t start, std::int32_t limit, std::int32_t count, const LocateConstants& constants,
                           Reader node) {
  const core::Vec4 point{x, 0.0f, z, 0.0f};
  std::int32_t at = start;
  for (std::int32_t moves = 1;; ++moves) {
    const EndLineCrosses crosses = endLineCrosses(node(at), node(nextNodeIndex(at, count)), point, constants.scale);
    // The original takes the cross products in the plane (x and z as the first two lanes): the negations of the y of the search's,
    // exactly, because the products commute and the subtraction is antisymmetric.
    if (constants.threshold <= -crosses.farLine && constants.threshold <= -crosses.nearLine) return at;
    at = ringOffset(at, moves, (moves & 1) != 0, count);
    if (limit < moves) return start;
  }
}

// 0x20ADD0: the segment around the node nearest to the point (x, z). `ceiling` is the distance the samples must beat (FLT_MAX, which
// the original reads from its data at 0x333B14).
template <class Reader>
std::int32_t locateSegment(float x, float z, std::int32_t count, float ceiling, const LocateConstants& constants, Reader node) {
  using namespace segment_locate_detail;
  const std::int32_t nearest = nearestSample(x, z, count, ceiling, node);
  const std::int32_t nearer = narrowToNearest(x, z, nearest, count / kCoarseSamples / 2, count, node);
  return walkToSegment(x, z, nearer, kWalkLimit, count, constants, node);
}

}  // namespace kamata::sim
