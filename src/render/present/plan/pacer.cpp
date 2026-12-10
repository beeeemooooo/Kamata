#include "render/present/plan/pacer.h"

#include <algorithm>
#include <cstdlib>
#include <string>

namespace kamata::render {

namespace {

// The tolerance for calling a display rate a multiple of 60: 0.5 %, in parts of a thousand.
constexpr std::int64_t kToleranceThousandths = 5;
// A period above a second is no display (and keeps `60 * period` far from overflowing).
constexpr core::Nanoseconds kLongestPeriod = kNanosecondsPerSecond;

Pacing fixed(std::uint32_t framesPerTick, core::Nanoseconds framePeriod) {
  Pacing pacing;
  pacing.kind = PacingKind::Fixed;
  pacing.framesPerTick = framesPerTick;
  pacing.framePeriod = framePeriod;
  return pacing;
}

// How many whole pictures of `pacing` the display time skipped since the last one (a period and a half is the threshold: a flip that is only a little late is not
// a drop).
std::uint32_t countDropped(const Pacing& pacing, core::Nanoseconds elapsed) {
  if (pacing.kind == PacingKind::Uncapped || pacing.framePeriod <= 0 || elapsed <= pacing.framePeriod + pacing.framePeriod / 2) return 0;
  return static_cast<std::uint32_t>((elapsed + pacing.framePeriod / 2) / pacing.framePeriod - 1);
}

}  // namespace

Pacing fixedPacing(std::uint32_t picturesPerTick) {
  const std::uint32_t pictures = std::max<std::uint32_t>(picturesPerTick, 1);
  return fixed(pictures, (kNanosecondsPerSecond + kTicksPerSecond * pictures / 2) / (kTicksPerSecond * pictures));
}

Pacing uncappedPacing(core::Nanoseconds minPicturePeriod, core::Nanoseconds tightestPicturePeriod) {
  Pacing pacing;
  pacing.kind = PacingKind::Uncapped;
  pacing.minPicturePeriod = std::max<core::Nanoseconds>(minPicturePeriod, 0);
  pacing.tightestPicturePeriod = std::max<core::Nanoseconds>(tightestPicturePeriod, 0);
  pacing.framePeriod = (kNanosecondsPerSecond + kTicksPerSecond - 1) / kTicksPerSecond;   // rounded up: a picture a whole tick late counts a whole tick (16,666,666 ns would fall short of one)
  return pacing;
}

core::Outcome<Pacing> choosePacing(const DisplayDescription& display) {
  using Result = core::Outcome<Pacing>;
  const core::Nanoseconds period = display.variableRefresh ? display.fastestPeriod : display.refreshPeriod;
  if (period <= 0 || period > kLongestPeriod) return Result::failure("the display has no usable refresh period (" + std::to_string(period) + " ns)");
  const std::int64_t scaled = kTicksPerSecond * period;  // a multiple of 60 Hz has scaled * multiple == 1e9

  if (display.variableRefresh) {
    // The largest multiple of 60 the panel reaches, to the same half percent as a fixed display (a panel that reports 239.96 Hz is a 240 Hz panel; one that
    // reports 8,333,334 ns is 120 Hz): the pictures are paced by our own timer at that rate, at the top of the panel's range (ours).
    const std::int64_t reach = kNanosecondsPerSecond * (1000 + kToleranceThousandths) / (1000 * scaled);
    if (reach < 1) return Result::failure("the display refreshes below 60 Hz at its best (a period of " + std::to_string(period) + " ns): the simulation would run slow");
    return Result::success(fixedPacing(static_cast<std::uint32_t>(reach)));
  }
  const std::int64_t multiple = (kNanosecondsPerSecond + scaled / 2) / scaled;
  if (multiple < 1 || scaled > kNanosecondsPerSecond + kNanosecondsPerSecond * kToleranceThousandths / 1000) {
    return Result::failure("the display refreshes below 60 Hz (a period of " + std::to_string(period) + " ns): the simulation would run slow");
  }
  const bool whole = std::abs(scaled * multiple - kNanosecondsPerSecond) * 1000 <= kNanosecondsPerSecond * kToleranceThousandths;
  Pacing pacing = whole ? fixed(static_cast<std::uint32_t>(multiple), period) : Pacing{};
  if (!whole) {
    pacing.kind = PacingKind::Accumulated;
    pacing.framePeriod = period;
  }
  return Result::success(pacing);
}

PacerState rebasePacer(const PacerState& state) {
  PacerState rebased;
  rebased.frame = state.frame;
  return rebased;
}

PacerState rebasePacer(const PacerState& state, const Pacing& from, const Pacing& to) {
  PacerState rebased = rebasePacer(state);
  const bool samePattern = from.kind == PacingKind::Fixed && to.kind == PacingKind::Fixed && std::max<std::uint32_t>(from.framesPerTick, 1) == std::max<std::uint32_t>(to.framesPerTick, 1);
  if (samePattern) rebased.phase = state.phase;
  return rebased;
}

namespace {

// Fixed: the tick before every N-th picture; one picture to a tick shows the newest state, more show the last two, a step further each picture, the tick's own
// picture on the older. With `catchUp` the dropped pictures' places in the pattern pass too, and each of them that was a tick's owes it (the picture shown steps them all, at most
// `kMaxTicksPerPicture`); without it the pattern goes on from the next place and the dropped pictures' ticks are lost.
void fixedTiming(const Pacing& pacing, const PacerState& state, FrameTiming& timing, PacerState& next) {
  const std::uint32_t pictures = std::max<std::uint32_t>(pacing.framesPerTick, 1);
  const std::uint32_t skipped = pacing.catchUp ? timing.dropped : 0;
  const std::uint64_t first = state.phase % pictures;       // the place of the first picture owed
  const std::uint64_t last = first + skipped;                // the place of the picture shown
  // The places first..last that are 0 modulo `pictures`.
  const std::uint64_t owed = last / pictures + (first == 0 ? 1 : 0);   // `first` is below `pictures`, so the multiples of it in first..last are those of last / pictures, and place 0 itself
  timing.ticks = static_cast<std::uint32_t>(std::min<std::uint64_t>(owed, pacing.catchUp ? kMaxTicksPerPicture : 1));
  const std::uint32_t shown = static_cast<std::uint32_t>(last % pictures);
  timing.alpha = pictures == 1 ? 1.0f : static_cast<float>(shown) / static_cast<float>(pictures);
  next.phase = (shown + 1) % pictures;
}

// Accumulated: the time since the last tick in 1/60 ns; a tick when it holds one, never more than one owed. The game time of dropped pictures is lost: a late
// flip counts as one period, not as the time it took. With `catchUp` (the own clock at a rate that is no multiple of 60, owner 2026-11-29) the game time follows the clock: a late picture counts the time it took,
// at most `kMaxTicksPerPicture` ticks' worth, and steps the ticks that time holds (up to that many); what a longer stall holds is lost, so that nothing runs away after a load or a window drag.
void accumulatedTiming(const Pacing& pacing, const PacerState& state, core::Nanoseconds elapsed, FrameTiming& timing, PacerState& next) {
  if (!state.started) {
    timing.ticks = 1;
  } else if (pacing.catchUp && pacing.kind == PacingKind::Accumulated) {
    const core::Nanoseconds mostCounted = (kMaxTicksPerPicture * kNanosecondsPerSecond + kTicksPerSecond - 1) / kTicksPerSecond;   // (rounded up: the time of `kMaxTicksPerPicture` whole ticks)
    std::int64_t carried = state.carried + std::min(elapsed, mostCounted) * kTicksPerSecond;
    timing.ticks = static_cast<std::uint32_t>(std::min<std::int64_t>(carried / kNanosecondsPerSecond, kMaxTicksPerPicture));
    carried -= static_cast<std::int64_t>(timing.ticks) * kNanosecondsPerSecond;
    next.carried = std::min(carried, kNanosecondsPerSecond - 1);
  } else {
    // A tick's time at most for a picture that is late (dropped on a grid; slower than 60 a second uncapped): the carried time then stays below a tick and no picture steps two.
    const core::Nanoseconds counted = timing.dropped > 0 ? pacing.framePeriod : pacing.kind == PacingKind::Uncapped ? std::min(elapsed, pacing.framePeriod) : elapsed;
    std::int64_t carried = state.carried + counted * kTicksPerSecond;
    const bool tick = carried >= kNanosecondsPerSecond;
    timing.ticks = tick ? 1 : 0;
    if (tick) carried -= kNanosecondsPerSecond;
    next.carried = std::min(carried, kNanosecondsPerSecond - 1);
  }
  timing.alpha = static_cast<float>(next.carried) / static_cast<float>(kNanosecondsPerSecond);
}

}  // namespace

PacerStep advancePacer(const Pacing& pacing, const PacerState& state, core::Nanoseconds predictedDisplay) {
  PacerStep step;
  FrameTiming& timing = step.timing;
  PacerState& next = step.next;
  next = state;
  timing.display = predictedDisplay;
  timing.frame = state.frame;
  timing.picturePeriod = pacing.framePeriod;

  const core::Nanoseconds elapsed = state.started ? std::max<core::Nanoseconds>(predictedDisplay - state.lastDisplay, 0) : 0;
  timing.dropped = state.started ? countDropped(pacing, elapsed) : 0;
  if (pacing.kind == PacingKind::Fixed) {
    fixedTiming(pacing, state, timing, next);
  } else {
    accumulatedTiming(pacing, state, elapsed, timing, next);
  }
  next.started = true;
  next.frame = state.frame + 1;
  next.lastDisplay = predictedDisplay;
  return step;
}

}  // namespace kamata::render
