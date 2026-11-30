#pragma once
// The start-line block of the course (docs/behaviour/setup-and-seed.md 6.3): disc data that `SimData` holds and the placement of the cars reads.
#include <array>
#include <cstdint>

#include "sim/race.h"

namespace kamata::sim {

// The start-line block (hub +0x370, installed by 0x215CA8 from the disc): two words that start the segment of the first slot, the halfwords that move it on
// from slot to slot, and a record a slot (x, z and a heading offset). Slots are the grid places of the pool's cars (at most the 14 of the pool).
struct StartSlot {
  float x, z, heading;
};
struct StartGrid {
  std::int32_t firstWord;                          // +0x0
  std::array<std::int32_t, 2> gates;               // +0x4 and +0x8: the two nodes a lap's sections are counted at (hub +0x24, +0x28; the rules, 0x214788)
  std::int32_t secondWord;                         // +0xC
  std::array<std::int16_t, kMaxRaceCars> gaps;     // +0x20, one a slot
  std::array<StartSlot, kMaxRaceCars> slots;       // +0x50, 16 bytes a slot
};

}  // namespace kamata::sim
