#pragma once
// The course is a ring of nodes (0x20C790 and its relatives walk it), and the extents of the cars that run on it.
#include <cstdint>

#include "core/convert.h"
#include "core/vec4.h"

namespace kamata::sim {

// The node after `index` in a ring of `count` nodes. `count` must be positive: the original traps (break 7) on zero, and a
// course always has nodes.
inline std::int32_t nextNodeIndex(std::int32_t index, std::int32_t count) { return core::addWrapped(index, 1) % count; }

// 0x20B4F8: the segment after `index` as that function finds it, by a compare and a subtraction (one step on, or round to the start)
// where nextNodeIndex takes a remainder. They agree for an index below `2 * count - 1`; from there this one stays a lap
// behind (`segmentAfter(15, 8)` is 8, `nextNodeIndex(15, 8)` is 0).
inline std::int32_t segmentAfter(std::int32_t index, std::int32_t count) {
  const std::int32_t next = core::addWrapped(index, 1);
  return next < count ? next : core::subtractWrapped(next, count);
}

// 0x20C6D0: the point `t` of the way from node point `from` to the next one, as the game's three vector helpers compute it
// (subtract, scale, add) on four floats. The original keeps the points on its stack with only x, y and z stored; the unwritten
// w slots are dead (the callers overwrite w), so they are zero here.
inline core::Vec4 interpolateCoursePoint(core::Vec4 from, core::Vec4 to, float t) {
  from.w = 0.0f;
  to.w = 0.0f;
  return core::add(core::scale(core::subtract(to, from), t), from);
}

// 0x2046F8: the node `offset` steps from `index` along the ring (up the node numbers when `ascending`, else down them), for a ring of `count`
// nodes. `count` must be positive (the original traps on zero, as for nextNodeIndex), and a backward step of more than
// `index + count` gives a negative index, as in the original.
inline std::int32_t ringOffset(std::int32_t index, std::int32_t offset, bool ascending, std::int32_t count) {
  const std::uint32_t moved = static_cast<std::uint32_t>(index) + (ascending ? static_cast<std::uint32_t>(offset) : 0u - static_cast<std::uint32_t>(offset));
  return static_cast<std::int32_t>(moved + static_cast<std::uint32_t>(count)) % count;
}

// 0x2138B0: the signed distance from node `target` to node `index` on the ring, the short way round: a difference of more than half
// the ring is taken the other way (`count` / 2 rounds toward zero, as the original's division does).
inline std::int32_t ringDifference(std::int32_t index, std::int32_t target, std::int32_t count) {
  const std::int32_t difference = static_cast<std::int32_t>(static_cast<std::uint32_t>(index) - static_cast<std::uint32_t>(target));
  const std::int32_t half = count / 2;
  if (half < difference) return static_cast<std::int32_t>(static_cast<std::uint32_t>(difference) - static_cast<std::uint32_t>(count));
  if (difference < -half) return static_cast<std::int32_t>(static_cast<std::uint32_t>(difference) + static_cast<std::uint32_t>(count));
  return difference;
}

// 0x20C890 and 0x2158D8: a difference of nodes brought to the short way round a ring of `count` (a difference of exactly half the ring
// is taken the other way round, as the original's comparison does). `count` must be positive.
inline std::int32_t shortWayRound(std::int32_t gap, std::int32_t count) {
  if (!(gap < count / 2)) gap = static_cast<std::int32_t>(static_cast<std::uint32_t>(gap) - static_cast<std::uint32_t>(count));
  if (gap < -count / 2) gap = static_cast<std::int32_t>(static_cast<std::uint32_t>(gap) + static_cast<std::uint32_t>(count));
  return gap;
}

// 0x20C890: the size of the gap from node `from` to node `to`, going the short way round a ring of `count` (a gap of exactly half the
// ring is taken the other way, as the original's comparison does); always zero or more.
inline std::int32_t ringGapMagnitude(std::int32_t from, std::int32_t to, std::int32_t count) {
  const std::int32_t gap = shortWayRound(static_cast<std::int32_t>(static_cast<std::uint32_t>(to) - static_cast<std::uint32_t>(from)), count);
  return gap < 0 ? static_cast<std::int32_t>(0u - static_cast<std::uint32_t>(gap)) : gap;
}

// 0x2990C8: whether node `first` is more than half the ring ahead of node `second` (the distance from `second` forwards to `first`,
// taken round the ring, is more than half of it); 0x2990C8 swaps the two when it is.
inline bool moreThanHalfRoundAhead(std::int32_t first, std::int32_t second, std::int32_t count) {
  std::int32_t distance = static_cast<std::int32_t>(static_cast<std::uint32_t>(first) - static_cast<std::uint32_t>(second));
  if (distance < 0) distance = static_cast<std::int32_t>(static_cast<std::uint32_t>(distance) + static_cast<std::uint32_t>(count));
  return count / 2 < distance;
}

// 0x2990C8: two nodes put in order for a walk from `second` forwards to `first`: swapped when `first` is more than half the ring ahead.
struct RingPair {
  std::int32_t first, second;
  bool swapped;
};

inline RingPair orderOnRing(std::int32_t first, std::int32_t second, std::int32_t count) {
  if (moreThanHalfRoundAhead(first, second, count)) return {second, first, true};
  return {first, second, false};
}

// 0x299108: whether `node` is on the ring from one of two nodes to the other (the pair put in order as 0x2990C8 does, each value that is
// in front of the pair's second moved a lap on, the node then not past the first).
inline bool nodeInRingRange(std::int32_t node, std::int32_t a, std::int32_t b, std::int32_t count) {
  const RingPair pair = orderOnRing(a, b, count);
  std::int32_t first = pair.first;
  if (first < pair.second) first = static_cast<std::int32_t>(static_cast<std::uint32_t>(first) + static_cast<std::uint32_t>(count));
  if (node < pair.second) node = static_cast<std::int32_t>(static_cast<std::uint32_t>(node) + static_cast<std::uint32_t>(count));
  return !(first < node);
}

// 0x299268 and 0x2992F8: from node `second` going forward round the ring of `count`, the first node up to and including node `first`
// whose flag word (`flagWordAt(node)`) has bit `bit` set, or -1. The two are put in order first as 0x2990C8 does (swapped when `first` is
// more than half the ring ahead of `second`). Both nodes must be in [0, count): the original does not end otherwise.
template <class FlagWordAt>
std::int32_t firstFlaggedNode(std::int32_t first, std::int32_t second, std::int32_t count, std::uint32_t bit, FlagWordAt flagWordAt) {
  const RingPair pair = orderOnRing(first, second, count);
  first = pair.first;
  std::int32_t node = pair.second;
  for (;;) {
    const bool flagged = ((flagWordAt(node) >> bit) & 1u) != 0;
    if (node == first) return flagged ? node : -1;
    if (flagged) return node;
    ++node;
    if (node == count) node = 0;
  }
}

struct CarExtent {
  float forward, backward;  // how far the car reaches along the track each way (the inputs of extentGap)
};

// 0x204C28: the distance from one record's extent to the other's, plus a half; which pair of extents depends on `alternate`. The
// record's two extents are assumed to be its forward and backward ones.
inline float extentGap(float firstForward, float firstBackward, float secondForward, float secondBackward, bool alternate) {
  return alternate ? (secondForward - firstBackward) + 0.5f : (-secondBackward + firstForward) + 0.5f;
}

}  // namespace kamata::sim
