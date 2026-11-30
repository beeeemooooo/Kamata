#pragma once
// 0x2146B0 and 0x214738: a count of ticks as the milliseconds the game shows, with the low four bits of a draw of the game's first stream added (the shown time
// jitters in its last digit: ours to say "assumed", the draw is the original's and moves the stream the tree reads). The first takes the lap clock's step
// (gp - 0x590C), the second the game's time step; both words hold 1/60 in the game's data section.
#include <cstdint>

#include "core/convert.h"

namespace kamata::sim {

// `draw` is the value the stream gave (`nextRandom(...).value`); the caller draws it, so that the order of the draws is the caller's.
[[nodiscard]] inline std::int32_t displayMilliseconds(std::int32_t ticks, float step, std::uint32_t draw) {
  const float seconds = static_cast<float>(ticks) * step;
  return core::softFloatToInt32(seconds * 1000.0f) + static_cast<std::int32_t>(draw & 0xFu);
}

}  // namespace kamata::sim
