#pragma once
// What the course says about a node and what a car makes of it: 0x20DF30 (two small words about a node: one from the flag word of the
// node and the game's state, one from the two flagged-node searches), 0x204338 (a car follows those words: its bits change, a hold
// counter is set from its distance across the segment, and a detour starts when it is fast enough and ends once the car is far enough
// round the ring from where it started). Ported from the
// instruction order; the roles are assumed. Pure functions of values; where the values live is in
// src/sim/node_stage.h (the stage of 0x204338), tests/v1/thunks/thunk_20df30.cpp, node_state_record.h and docs/behaviour/fields-car.md.
#include <cstdint>

#include "core/convert.h"
#include "sim/course.h"

namespace kamata::sim {

// 0x20DF30 with mode 0: 7 or 0 by the game's state (7 when it is 2), with the low two bits set when bit 30 of the node's flag word is.
inline std::uint32_t nodeBitsFromFlags(std::int32_t courseSub, std::uint32_t flagWord) {
  const std::uint32_t base = courseSub == 2 ? 7u : 0u;
  return ((flagWord >> 30) & 1u) != 0 ? (base | 3u) : base;
}

// 0x20DF30 with mode 1: bit 0 when the first search (bit 12) found a node, bit 1 when the second (bit 13) did.
inline std::uint32_t nodeBitsFromSearches(std::int32_t firstFound, std::int32_t secondFound) {
  return (firstFound >= 0 ? 1u : 0u) | (secondFound >= 0 ? 2u : 0u);
}

// 0x20DF30 whole: the mode is a 64-bit register of the caller's. Mode 0 reads the node's flag word (`flagWordOf(node)`) and the game's state, mode 1 runs
// the two searches for a flagged node (`flaggedNode(node, second, bit)`: bit 12, then bit 13), any other mode gives 1.
template <class FlagWordOf, class FlaggedNode>
std::uint32_t nodeBits(std::int64_t mode, std::int32_t node, std::int32_t second, std::int32_t courseSub, FlagWordOf&& flagWordOf, FlaggedNode&& flaggedNode) {
  if (mode == 0) return nodeBitsFromFlags(courseSub, flagWordOf(node));
  if (mode != 1) return 1;
  const std::int32_t first = flaggedNode(node, second, 12);
  return nodeBitsFromSearches(first, flaggedNode(node, second, 13));
}

struct DetourInputs {
  std::uint32_t bits;                // the car's bits so far
  std::int32_t hold;
  float across;                      // the car's distance across its segment, times 1000 and taken to an integer: the low byte sets the hold
  std::int32_t carClass;
  float speed, speedFloor;
  std::int16_t movingAlong;          // 0: bit 0 of the search word decides, otherwise bit 1
  std::int16_t phase;
  std::int32_t anchor;
  std::int32_t node;
  std::int32_t courseSub;            // for nodeBitsFromFlags
  std::uint32_t flagWord;            // the flag word of the car's node
  std::int32_t nodeCount;            // the course's node count (not the key ring), for the distance from the anchor
};

struct DetourResult {
  std::uint32_t bits;
  std::int32_t hold;
  std::int16_t phase;
  std::int32_t anchor;
};

inline constexpr std::int32_t kSpecialCarClass = 0x11;
inline constexpr std::int32_t kDetourEnds = 0x65;  // the distance (in nodes) at which a detour is over
inline constexpr std::int16_t kDetourRunning = 1;

// `searchWord` gives the second word of 0x20DF30 when asked (for a fast car only: it walks the course). The result is the new state;
// what did not change is written back unchanged, which the original does not do and which changes no byte.
template <class SearchWord>
DetourResult stepDetour(const DetourInputs& in, SearchWord searchWord) {
  DetourResult out{in.bits, in.hold, in.phase, in.anchor};
  out.bits = nodeBitsFromFlags(in.courseSub, in.flagWord);
  if (in.bits != out.bits) {
    const std::int32_t byte = core::softFloatToInt32(in.across * 1000.0f) & 0xFF;
    out.hold = (byte * 0x3C) >> 8;
  }
  if (in.carClass == kSpecialCarClass) {
    out.hold = 0;
    out.bits |= 4u;
  }
  if (in.speedFloor < in.speed) {
    const std::uint32_t word = searchWord();
    if ((in.movingAlong == 0 ? word & 1u : word & 2u) != 0) {
      out.phase = kDetourRunning;
      out.anchor = in.node;
    }
  }
  if (out.phase == kDetourRunning) {
    const std::int32_t gap = ringDifference(in.node, out.anchor, in.nodeCount);
    const std::int32_t size = gap < 0 ? static_cast<std::int32_t>(0u - static_cast<std::uint32_t>(gap)) : gap;
    if (size >= kDetourEnds) out.phase = 0;
  }
  return out;
}


}  // namespace kamata::sim
