#pragma once
// The bursts of sparks that are still alive (ours, D452 and D453): the picture needs the bursts the trigger started in the last 60 ticks, and the simulation keeps no slot (D451), so the
// view side holds them as a ring of eight, beside the state and outside its hash (`ViewRun`, as the light trails are). A burst lives 60 ticks, the original's hard cap on a slot's
// life (the draw counts one a tick up to 60 and then frees the slot, 0x2A2EF0); the original may free it earlier, when every spark of it has died, so the log keeps a burst at least as
// long as the original does and the picture is the same (a burst with no spark alive draws nothing). The eight is the original's eight slots: a ninth burst takes the place of the
// oldest, where the original would refuse it (D167, a delta of ours that the census never reached: at most five slots were in use). Plain values, copied with `=`.
#include <array>
#include <cstddef>
#include <cstdint>

#include "sim/events.h"

namespace kamata::sim {

inline constexpr std::size_t kSparkBurstLogSize = 8;
inline constexpr std::uint32_t kSparkBurstLife = 60;   // ticks

struct SparkBurstLogEntry {
  std::uint32_t tick;        // the log's clock after the tick that started it
  SparkBurstEvent burst;
};

// The entries from `first`, `count` of them, oldest first; the ring's cursor is `first`. `clock` is the log's own count of the ticks it has been stepped through: not the race's clock (`Race::raceClock`),
// which counts only while a race is run by the race's own flow and stands still in the attract demo and in a replay, where the bursts of sparks never aged and stayed where they were thrown (playtest 5).
struct SparkBurstLog {
  std::array<SparkBurstLogEntry, kSparkBurstLogSize> entries{};
  std::uint32_t first = 0;
  std::uint32_t count = 0;
  std::uint32_t clock = 0;

  // The `index`th live burst, oldest first.
  const SparkBurstLogEntry& at(std::size_t index) const { return entries[(first + index) % kSparkBurstLogSize]; }
  // How many ticks the `index`th live burst has lived: 0 in the tick that started it.
  std::uint32_t ageOf(std::size_t index) const { return clock - at(index).tick; }
};

// After a tick (every tick of a view that is run, in a race, the demo or a replay): the clock counts, the tick's bursts join the log (the oldest goes when eight are live), then every burst whose age has
// reached the life goes. The entries are in the order the ticks ran, so only the oldest can be too old.
inline void stepSparkLog(SparkBurstLog& log, const Events& events) {
  ++log.clock;
  for (const SparkBurstEvent& burst : events.sparkBursts) {
    if (log.count == kSparkBurstLogSize) {
      log.first = (log.first + 1) % kSparkBurstLogSize;
      --log.count;
    }
    log.entries[(log.first + log.count) % kSparkBurstLogSize] = {log.clock, burst};
    ++log.count;
  }
  while (log.count > 0 && log.ageOf(0) >= kSparkBurstLife) {
    log.first = (log.first + 1) % kSparkBurstLogSize;
    --log.count;
  }
}

}  // namespace kamata::sim
