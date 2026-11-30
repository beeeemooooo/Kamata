#pragma once
// The random picks of the sound loader (0x2998D0, state 7; docs/behaviour/fields-sound.md 18): the loader reseeds the C library's generator with the frame counter plus one
// (state 0) and then makes eight draws, in this order, each of which chooses between a few clips of the same kind (two or three variants of an announcer's call). The loader
// of the data (`load::loadSoundData`) turns the choices into archive entries. A pure rule over the generator, so that the set-up's order of draws is stated in one place; it is
// sim's because the race's generator goes on from `SoundClipPicks::libraryState` (the host's start of a race, K4 H).
#include <array>
#include <cstdint>

#include "core/library_random.h"

namespace kamata::sim {

inline constexpr std::size_t kClipDrawCount = 8;
// The number of results of each draw, in the original's order (`rand() & 1`, `rand() % 3`, `rand() % 5`).
inline constexpr std::array<std::uint32_t, kClipDrawCount> kClipDrawResults = {2, 3, 2, 3, 2, 3, 3, 5};

struct SoundClipPicks {
  std::array<std::uint8_t, kClipDrawCount> choice{};  // the result of each draw: below `kClipDrawResults[i]`
  std::uint32_t libraryState = 0;                     // the generator after the draws
};

// The loader's draws for a load that starts when the frame counter holds `frameWord`.
inline SoundClipPicks drawSoundClipPicks(std::uint32_t frameWord) {
  core::LibraryRandomStream random{frameWord + 1};  // 0x2D5F30 (srand) stores its argument as the state
  SoundClipPicks picks;
  for (std::size_t i = 0; i < kClipDrawCount; ++i) picks.choice[i] = static_cast<std::uint8_t>(random.value() % kClipDrawResults[i]);
  picks.libraryState = random.state;
  return picks;
}

}  // namespace kamata::sim
