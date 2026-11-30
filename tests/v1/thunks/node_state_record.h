#pragma once
// 0x20DF30 in guest memory (also called by 0x204338): the mode in a0 (a 64-bit register), the node in a1 and a second node in a2 (sim::nodeBits). Mode 0
// reads the node's flag word (the table at gp - 0x5614) and the game's state word at 0x01DBFCFC; mode 1 runs the two flagged-node searches
// (node_flags_record.h); any other mode gives 1.
#include "course_globals.h"
#include "node_flags_record.h"
#include "sim/node_state.h"

namespace kamata::v1 {

inline std::uint32_t nodeBits(Call& call, std::int64_t mode, std::int32_t node, std::int32_t second) {
  return sim::nodeBits(
      mode, node, second, mode == 0 ? call.readS32(globals::kGameState) : 0, [&](std::int32_t at) { return globals::nodeFlagWord(call, at); },
      [&](std::int32_t first, std::int32_t next, std::uint32_t bit) { return flaggedNode(call, first, next, bit); });
}

}  // namespace kamata::v1
