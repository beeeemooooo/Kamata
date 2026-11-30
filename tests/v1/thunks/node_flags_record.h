#pragma once
// The search for a flagged node of the course in guest memory (0x299268 with bit 12, 0x2992F8 with bit 13): the two nodes, the node
// count at gp - 0x592C, the table of flag words (one a node) the pointer at gp - 0x5614 points at. The original does not end for a node
// outside the course; the thunk traps on one (and on a count under 1) and finds none.
#include "course_globals.h"
#include "sim/course.h"
#include "thunk.h"

namespace kamata::v1 {

inline std::int32_t flaggedNode(Call& call, std::int32_t first, std::int32_t second, std::uint32_t bit) {
  const std::int32_t count = globals::nodeCount(call);
  if (count < 1 || first < 0 || first >= count || second < 0 || second >= count) {
    call.trap("a flagged node is searched outside the course");
    return -1;
  }
  return sim::firstFlaggedNode(first, second, count, bit, [&](std::int32_t node) { return globals::nodeFlagWord(call, node); });
}

// The functions themselves: the nodes in a0 and a1, the result in v0.
inline void findFlaggedNode(Call& call, std::uint32_t bit) {
  call.setResult(flaggedNode(call, static_cast<std::int32_t>(call.argument(0)), static_cast<std::int32_t>(call.argument(1)), bit));
}

}  // namespace kamata::v1
