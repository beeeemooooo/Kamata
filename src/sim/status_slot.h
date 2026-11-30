#pragma once
// 0x2289F8 (before it ends in the fading of the voices, 0x229168): the step of each of up to 16 status slots, once a tick. A slot has
// six levels that move by fixed steps in the directions its flags say and stay in 0 to 255, and an amount that grows or falls by a
// share of a ceiling its index looks up. The level that decides the others is `mode`: 0 and 1 let the first level fall (or, when it is
// at zero, the amount) and the second move down or up; 2 grows the amount to the ceiling (and the first level when it is there) and
// the second up. Whatever the mode, a held slot raises the third and fourth levels, a free slot of mode 0 lowers them, and any other
// free slot brings the third level to 0x30 and lowers the fourth. The roles are assumed. The helpers here are pure functions of values; the step
// over the status record is status_slot_stage.h.
#include <array>
#include <cstdint>

#include "core/convert.h"

namespace kamata::sim {

inline constexpr std::int32_t kStatusLevelStep = 0x20;
inline constexpr std::int32_t kStatusLevelRest = 0x30;
inline constexpr std::int32_t kStatusLevelMax = 0xFF;
inline constexpr std::int32_t kStatusPulseStep = 0x40;
inline constexpr std::int32_t kStatusPulseMask = 8;
inline constexpr float kStatusAmountShare = 0.0625f;

// The table of slots has up to 16, ended by the first whose index byte is negative (the voice fading, 0x229168, walks the same list).
inline constexpr std::int32_t kStatusSlotsMax = 16;

inline std::int32_t statusSlotsListed(const std::array<std::int8_t, kStatusSlotsMax>& index) {
  std::int32_t count = 0;
  while (count < kStatusSlotsMax && index[static_cast<std::size_t>(count)] >= 0) ++count;
  return count;
}

inline std::int32_t clampStatusLevel(std::int32_t value) {
  if (value < 0) return 0;
  return value < kStatusLevelMax + 1 ? value : kStatusLevelMax;
}

// Moves a level toward kStatusLevelRest by one step without passing it.
inline std::int32_t statusLevelTowardRest(std::int32_t level) {
  if (level < kStatusLevelRest) {
    const std::int32_t moved = core::addWrapped(level, kStatusLevelStep);
    return moved < kStatusLevelRest + 1 ? moved : kStatusLevelRest;
  }
  if (level < kStatusLevelRest + 1) return level;
  const std::int32_t moved = core::addWrapped(level, -kStatusLevelStep);
  return moved < kStatusLevelRest ? kStatusLevelRest : moved;
}

}  // namespace kamata::sim
