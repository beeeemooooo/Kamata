#pragma once
// 0x229168 (the second function in the generated symbol of 0x229138): the fade of the cars' light trails, once a tick (docs/behaviour/render-trails.md 1.2). A car (a status slot) keeps,
// for each of the game's two views, a ring of eight past entries; each entry holds the level of three lamp channels (0 the front lamps, 1 the tail lamps, 2 the centre lamp), and
// each tick every level falls by 9: a level that falls to zero or under (read as a signed byte after the subtraction) becomes zero. A channel is finished when none of its levels is left,
// which its flag byte says. The levels are written by the draw (`0x229290`, light_trails.h); the ribbons are drawn from them. Pure functions of values; where the values live is in
// tests/v1/thunks/thunk_229138.cpp and docs/behaviour/fields-car.md. (The roles were first read as the volumes of a sound; no reader of the table other than the trails' functions exists.)
#include <array>
#include <cstdint>

#include "core/convert.h"

namespace kamata::sim {

inline constexpr std::int32_t kTrailEntries = 8;
inline constexpr std::int32_t kFadeStep = 9;
inline constexpr std::int32_t kTrailCounterLimit = 16;

// The levels of one status slot of one view as the game keeps them in its trail table (state of the fade, which reads and writes them back; the draw writes the newest entry): three lamp
// channels of eight levels and a finished flag each. (The game's record also holds each entry's matrix, which is not state of the tree: light_trails.h.)
inline constexpr std::size_t kTrailChannels = 3, kTrailSlots = 16, kTrailViews = 2;
struct TrailLevels {
  std::array<std::array<std::uint8_t, kTrailEntries>, kTrailChannels> levels;
  std::array<std::uint8_t, kTrailChannels> finished;
};
static_assert(sizeof(TrailLevels) == kTrailChannels * kTrailEntries + kTrailChannels, "bytes only: nothing between them");

struct FadedChannel {
  std::array<std::uint8_t, kTrailEntries> levels;
  bool finished;  // no level is left
};

inline FadedChannel fadeChannel(const std::array<std::uint8_t, kTrailEntries>& levels) {
  FadedChannel out{};
  out.finished = true;
  for (std::size_t i = 0; i < levels.size(); ++i) {
    const std::uint8_t fallen = static_cast<std::uint8_t>(levels[i] - kFadeStep);
    if (static_cast<std::int8_t>(fallen) > 0) {
      out.levels[i] = fallen;
      out.finished = false;
    } else {
      out.levels[i] = 0;
    }
  }
  return out;
}

// The counter the fade keeps: it counts the ticks and starts again at 16. The newest entry is the counter over two.
inline std::int32_t nextTrailCounter(std::int32_t counter) {
  const std::int32_t next = core::addWrapped(counter, 1);
  return next < kTrailCounterLimit ? next : 0;
}

}  // namespace kamata::sim
