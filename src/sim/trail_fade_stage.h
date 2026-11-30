#pragma once
// 0x229168: the fade of the light trails (trail_fade.h has the arithmetic): the tick is counted, and every slot of both views, up to the first whose status slot has a negative index, has its
// three channels of levels faded. The levels are the trail table's, which the draw reads and writes (`Facts::trailLevels`).
#include <array>
#include <cstdint>

#include "sim/trail_fade.h"

namespace kamata::sim {

using TrailTable = std::array<std::array<TrailLevels, kTrailSlots>, kTrailViews>;

// `slots` is how many status slots are listed (status_slot.h `statusSlotsListed`); one trail record for each is assumed. False, with nothing changed, when that is more slots than the table
// holds (ours: the original reads past it).
[[nodiscard]] inline bool stepTrailFade(std::uint32_t& counter, std::int32_t slots, TrailTable& table) {
  if (slots < 0 || static_cast<std::size_t>(slots) > kTrailSlots) return false;
  counter = static_cast<std::uint32_t>(nextTrailCounter(static_cast<std::int32_t>(counter)));
  for (std::size_t view = 0; view < kTrailViews; ++view)
    for (std::size_t slot = 0; slot < static_cast<std::size_t>(slots); ++slot)
      for (std::size_t channel = 0; channel < kTrailChannels; ++channel) {
        TrailLevels& trail = table[view][slot];
        const FadedChannel faded = fadeChannel(trail.levels[channel]);
        trail.levels[channel] = faded.levels;
        trail.finished[channel] = faded.finished ? 1 : 0;
      }
  return true;
}

}  // namespace kamata::sim
