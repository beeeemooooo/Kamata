#include "host/view_presses.h"

#include <algorithm>
#include <cstdio>

#include "core/race_mode.h"
#include "host/race_source.h"

namespace kamata::host {

ViewPressVerdict judgeViewPresses(std::span<const std::uint64_t> ticks, std::uint64_t limit, std::uint64_t flyoverTicks, bool twoPlayers) {
  ViewPressVerdict verdict;
  if (ticks.empty()) return verdict;
  if (twoPlayers) {
    verdict.refusal = "--race-press view@T: the two-player race has one view from the car, so the view button changes nothing there";
    return verdict;
  }
  const std::uint64_t last = *std::max_element(ticks.begin(), ticks.end());
  if (last >= limit) {
    verdict.refusal = "--race-press view@" + std::to_string(last) + " is past the run's last tick (the run steps " + std::to_string(limit) + " ticks, 0 to " + std::to_string(limit == 0 ? 0 : limit - 1) + ")";
    return verdict;
  }
  const std::uint64_t first = *std::min_element(ticks.begin(), ticks.end());
  if (flyoverTicks != 0 && first < flyoverTicks) {
    verdict.warning = "--race-press view@" + std::to_string(first) + " is in the race-start flyover (about " + std::to_string(flyoverTicks) + " ticks, the game's mode 0): the view button does nothing there; press after it";
  }
  return verdict;
}

core::Status checkViewPresses(std::span<const std::uint64_t> ticks, const RaceSource& source, std::uint64_t limit) {
  const std::uint64_t flyover = source.start().introTicks != 0 ? source.start().introTicks : kDesignedFlyoverTicks;
  const ViewPressVerdict verdict = judgeViewPresses(ticks, limit, flyover, source.start().config.mode == core::RaceMode::TwoPlayers);
  if (!verdict.refusal.empty()) return core::failed(verdict.refusal);
  if (!verdict.warning.empty()) std::printf("warning: %s\n", verdict.warning.c_str());
  return core::done();
}

}  // namespace kamata::host
