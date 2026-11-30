#include "host/pacing_choice.h"

#include <utility>

namespace kamata::host {

namespace {

// The one rule of catch-up, a function of the rate asked for, the pacing's kind and the presentation, applied once to every pacing made here (the fallback's included). A pacing on the program's own clock at the game's own
// rate, 60 pictures a second (`--rate 60`, `rate = 60`, and the fallback), steps the ticks of the pictures the display could not show (owner, 2026-11-25, "Yes, always 60"); so does the own clock at a rate that is no
// multiple of 60 (Accumulated pacing: `--rate 90`, and the display's own 90, 144, 165 Hz under Wine or Proton, which is on the own clock) (owner, 2026-11-29: a missed flip must not slow the game). The display's pacing
// (the compositor's refresh, trusted) and the other own-clock rates keep "late picture, never a tick".
bool catchesUp(const RateChoice& rate, render::PacingKind kind, Presentation presentation) {
  if (rate.isFixed()) return rate.hertz == render::kTicksPerSecond || kind == render::PacingKind::Accumulated;
  return presentation == Presentation::OwnClock && kind == render::PacingKind::Accumulated;
}

// `--rate uncapped`: the pictures come as fast as the machine draws them, presented with tearing, the tick 60 a second and each picture interpolated to its own time (`render::uncappedPacing`). It beats
// `--vrr` (a panel's top rate is what it replaces). A system that allows no tearing gets the display's own pacing and is told why: a refusal would leave the player without a game.
core::Outcome<PacingChoice> uncappedFor(const PacingRequest& request, const CompositorTiming& compositor) {
  if (!request.tearingAvailable) {
    PacingRequest shown = request;
    shown.rate = RateChoice();
    shown.variableRefresh = false;   // uncapped beats --vrr with or without tearing: the fallback is the display's own pacing
    auto choice = choosePacingFor(shown, compositor);
    if (choice.ok()) choice.value.description = "uncapped needs tearing presents, which this system does not allow, so the display's rate is used: " + choice.value.description;
    return choice;
  }
  PacingChoice choice;
  choice.pacing = render::uncappedPacing();
  choice.presentation = Presentation::OwnClockTearing;
  choice.description = "uncapped: pictures as fast as the machine draws them, presented with tearing";
  return core::Outcome<PacingChoice>::success(std::move(choice));
}

}  // namespace

bool wantsTearing(const PacingRequest& request) { return request.variableRefresh || request.fastForward || request.rate.isUncapped(); }

std::string tearingRefusal(const PacingRequest& request) {
  if (request.tearingAvailable) return {};
  if (request.rate.isUncapped()) return {};   // uncapped beats --vrr (`uncappedFor`): the display's pacing, not a refusal
  if (request.variableRefresh) return "--vrr: the system does not allow tearing presents (variable refresh needs a display and a driver that offer it)";
  if (request.fastForward) return "--fast-forward: the system does not allow tearing presents (the pictures would wait for the display)";
  return {};   // uncapped falls back to the display's pacing
}

std::string describePictures(const render::Pacing& pacing) {
  if (pacing.kind == render::PacingKind::Fixed) return std::to_string(pacing.framesPerTick) + " pictures to a tick";
  if (pacing.kind == render::PacingKind::Uncapped) return "a picture as soon as the last is done, 60 ticks a second, each picture interpolated to its own time";
  return "60 ticks a second (0 or 1 before a picture), each picture interpolated to its own time";
}

PacingChoice fallbackPacing() {
  PacingChoice choice;
  choice.pacing = render::fixedPacing(1);
  choice.presentation = Presentation::OwnClock;
  choice.pacing.catchUp = catchesUp(RateChoice(render::kTicksPerSecond), choice.pacing.kind, choice.presentation);
  choice.description = "60 a second on the program's own clock, the ticks of pictures the display cannot show caught up";
  return choice;
}

core::Outcome<PacingChoice> choosePacingFor(const PacingRequest& request, const CompositorTiming& compositor) {
  using Result = core::Outcome<PacingChoice>;
  if (request.fastForward) {
    // A developer's run (render-present.md 5c): one picture to a tick on the presenter's own timeline, presented without waiting for the vertical blank and never waited for.
    if (!request.rate.isDisplay() || request.variableRefresh) return Result::failure("pacing: --fast-forward paces nothing, so it takes neither --rate nor --vrr");
    PacingChoice fast;
    fast.pacing = render::fixedPacing(1);
    fast.presentation = Presentation::OwnClockTearing;
    fast.unpaced = true;
    fast.description = "fast-forward: a tick a picture as fast as the machine goes, no clock and no display wait";
    return Result::success(std::move(fast));
  }
  if (request.rate.isUncapped()) return uncappedFor(request, compositor);
  PacingChoice choice;
  core::Nanoseconds period = 0;   // the display's period, or for a variable-refresh panel the top of its range
  bool ownClock = true;
  std::string source;
  if (request.rate.isFixed()) {
    period = render::kNanosecondsPerSecond / request.rate.hertz;
    source = "the rate asked for, " + std::to_string(request.rate.hertz) + " a second, on the program's own clock";
  } else if (compositor.valid) {
    period = compositor.period;
    ownClock = request.variableRefresh;
    source = "the display's refresh, a period of " + std::to_string(compositor.period) + " ns";
  } else {
    period = render::kNanosecondsPerSecond / 60;
    source = "no timing from the compositor: 60 a second on the program's own clock";
  }
  render::DisplayDescription display;
  display.refreshPeriod = period;
  if (request.variableRefresh) {
    // A panel that waits for the picture: the pictures' own timer at the top of its range.
    display.variableRefresh = true;
    display.fastestPeriod = period;
    choice.presentation = Presentation::OwnClockTearing;
    choice.description = "variable refresh with " + source;
  } else {
    choice.presentation = ownClock ? Presentation::OwnClock : Presentation::DisplaySync;
    choice.description = source;
  }
  const auto pacing = render::choosePacing(display);
  if (!pacing.ok()) {
    // A display that refreshes below 60 Hz is not refused: the simulation still runs at 60.
    if (!request.variableRefresh && request.rate.isDisplay() && compositor.valid && period > render::kNanosecondsPerSecond / render::kTicksPerSecond) {
      PacingChoice fallback = fallbackPacing();
      fallback.description = "the display refreshes below 60 Hz (a period of " + std::to_string(period) + " ns): " + fallback.description;
      return Result::success(std::move(fallback));
    }
    return Result::failure("pacing: " + pacing.error);
  }
  choice.pacing = pacing.value;
  // The display's own rate, not a multiple of 60 (90, 144, 165 Hz), under Wine or Proton: the program's own clock at that rate, as `--rate 90` would be. Windows proper keeps the display-timed path (it measures fine on DXGI's real
  // statistics), and so does a multiple of 60 (120, 180, 240 Hz: Fixed pacing, a tick before every n-th picture; not shown to miss, owner's scope for K10).
  if (request.underWine && request.rate.isDisplay() && !request.variableRefresh && compositor.valid && choice.pacing.kind == render::PacingKind::Accumulated) {
    choice.presentation = Presentation::OwnClock;
    choice.description += ", paced on the program's own clock: under Wine or Proton the compositor's refresh grid is not the display's and the display-timed path misses flips at this rate";
  }
  choice.pacing.catchUp = catchesUp(request.rate, choice.pacing.kind, choice.presentation);
  return Result::success(std::move(choice));
}

}  // namespace kamata::host
