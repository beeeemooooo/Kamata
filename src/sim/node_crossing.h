#pragma once
// Whether a car has just gone past a node of the course (0x2138F0): two nodes of the car, the one it was at and the one it is at, lie within
// a quarter of the ring either side of the node and on opposite sides of it, in the order the course is driven. Assumed role from the
// arithmetic. A pure function of values; the ring is a positive count of nodes.
#include <cstdint>

#include "sim/course.h"

namespace kamata::sim {

inline std::int32_t absoluteDistance(std::int32_t distance) { return distance < 0 ? static_cast<std::int32_t>(0u - static_cast<std::uint32_t>(distance)) : distance; }

// `ascending`: the car drives up the node numbers (the reverse word, hub +0x10, is nonzero). Then the first node's distance from `node` is negative and the second's
// is not; the other way round when it drives down them. A distance of a quarter of the ring (`count / 4`) or more is too far (the original
// shifts a negative count with a correction that makes it the same division).
inline bool crossedNode(std::int32_t node, std::int32_t first, std::int32_t second, bool ascending, std::int32_t count) {
  const std::int32_t firstDistance = ringDifference(first, node, count);
  const std::int32_t secondDistance = ringDifference(second, node, count);
  const std::int32_t reach = count / 4;
  if (!(absoluteDistance(firstDistance) < reach)) return false;
  if (!(absoluteDistance(secondDistance) < reach)) return false;
  if (ascending) return firstDistance < 0 && !(secondDistance < 0);
  return !(firstDistance < 0) && secondDistance < 0;
}

}  // namespace kamata::sim
