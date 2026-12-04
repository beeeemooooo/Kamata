#pragma once
// The scripted presses of the race's view button (`--race-press view@T`, ours) checked against the race they are for, before the run: a press past the last tick the run steps would never happen (refused), a press in the two-player
// race changes nothing (refused: that race has one view), a press before the race-start flyover ends does nothing either (the game's mode is 0: a warning, because the flyover's length is the simulation's to compute). Pure.
#include <cstdint>
#include <span>
#include <string>

#include "core/status.h"

namespace kamata::host {

class RaceSource;

// The flyover's length in ticks for the warning when the source does not say (a designed race has no recorded `introTicks`): the game's own, 720 in the owner's race (docs/behaviour/pads.md 4.6, intro.md).
inline constexpr std::uint64_t kDesignedFlyoverTicks = 720;

struct ViewPressVerdict {
  std::string refusal;   // not empty: the run must not start
  std::string warning;   // not empty: said once, the run goes on
};

// `limit` is the number of ticks the run steps, `flyoverTicks` the length of the flyover (0: unknown, no warning).
ViewPressVerdict judgeViewPresses(std::span<const std::uint64_t> ticks, std::uint64_t limit, std::uint64_t flyoverTicks, bool twoPlayers);

// The same for a source: its start says the mode and the flyover. Prints the warning (once) and returns the refusal as a failure.
core::Status checkViewPresses(std::span<const std::uint64_t> ticks, const RaceSource& source, std::uint64_t limit);

}  // namespace kamata::host
