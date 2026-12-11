#include "host/pacing_choice.h"

#include <optional>
#include <utility>

#include "render/present/swapchain_presenter.h"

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

// `--vrr` on a panel whose top rate the compositor reports (owner, 2026-12-01): the uncapped path (pictures as fast as the machine draws them, each interpolated to its own time, presented with tearing so that
// the panel shows each at once), capped a little under the panel's top so that it never leaves its variable-refresh range. The cap is `kVrrCapPercent` of the top rate. Not for a panel whose capped rate would be
// under the game's 60 (the game would run slow at that rate: such a panel keeps the Fixed pacing at its top) nor for one the pacer cannot pace at all (the caller then fails as before).
std::optional<PacingChoice> variableRefreshFor(const CompositorTiming& compositor) {
  render::DisplayDescription top;
  top.refreshPeriod = compositor.period;
  top.variableRefresh = true;
  top.fastestPeriod = compositor.period;
  if (!compositor.valid || !render::choosePacing(top).ok()) return std::nullopt;
  const core::Nanoseconds cap = (compositor.period * 100 + kVrrCapPercent - 1) / kVrrCapPercent;   // rounded up: never above the percentage
  if (cap > render::kNanosecondsPerSecond / render::kTicksPerSecond) return std::nullopt;
  PacingChoice choice;
  choice.pacing = render::uncappedPacing(cap, compositor.period);   // the average cap, and no pair of pictures closer than the panel's own period
  choice.presentation = Presentation::OwnClockTearing;
  choice.description = "variable refresh: pictures as fast as the machine draws them, no faster than " + std::to_string(render::kNanosecondsPerSecond / cap) + " a second (" + std::to_string(kVrrCapPercent) +
                       " % of the panel's " + std::to_string((render::kNanosecondsPerSecond + compositor.period / 2) / compositor.period) + ") so that the panel stays in its variable-refresh range, presented with tearing";
  return choice;
}

// Whether the display mode's refresh wins over the compositor's period at the choice: Windows proper, the display's own rate asked for on the display's timing, a compositor that reports a period more than
// `render::RefreshFallback::kExpectedRatePercent` from the mode's.
bool modeOverrides(const PacingRequest& request, const CompositorTiming& compositor) {
  if (request.underWine || request.variableRefresh || !request.rate.isDisplay() || !compositor.valid || compositor.modePeriod <= 0) return false;
  const core::Nanoseconds apart = compositor.period > compositor.modePeriod ? compositor.period - compositor.modePeriod : compositor.modePeriod - compositor.period;
  return apart * 100 > compositor.modePeriod * render::RefreshFallback::kExpectedRatePercent;
}

}  // namespace

std::vector<render::Pacing> lowerRates(const render::Pacing& top) {
  std::vector<render::Pacing> lower;
  if (top.kind != render::PacingKind::Fixed || top.framesPerTick < 2 || top.framePeriod <= 0) return lower;
  for (std::uint32_t pictures = top.framesPerTick - 1; pictures >= 1; --pictures) {
    if (top.framesPerTick % pictures != 0) continue;
    render::Pacing level = render::fixedPacing(pictures);
    level.framePeriod = top.framePeriod * (top.framesPerTick / pictures);   // that many of the display's own periods: the own timeline keeps step with the flips
    level.catchUp = true;   // a level below is what the machine could do: the flips it still misses cost no game time (the tick stays 60 a second)
    lower.push_back(level);
  }
  return lower;
}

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

core::Outcome<PacingChoice> pacingForMode(core::Nanoseconds modePeriod) {
  using Result = core::Outcome<PacingChoice>;
  render::DisplayDescription display;
  display.refreshPeriod = modePeriod;
  const auto pacing = render::choosePacing(display);
  if (!pacing.ok()) return Result::failure("pacing: " + pacing.error);
  PacingChoice choice;
  choice.pacing = pacing.value;
  choice.presentation = Presentation::OwnClock;
  choice.pacing.catchUp = true;   // no refresh check and no ladder on this path: a machine that cannot hold the mode still gets 60 ticks a second
  choice.description = "the display mode's refresh, a period of " + std::to_string(modePeriod) + " ns, on the program's own clock";
  return Result::success(std::move(choice));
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
  if (request.variableRefresh && request.rate.isDisplay()) {   // an explicit `--rate N --vrr` keeps N as the top of the range (below)
    if (std::optional<PacingChoice> capped = variableRefreshFor(compositor)) return Result::success(std::move(*capped));
  }
  PacingChoice choice;
  core::Nanoseconds period = 0;   // the display's period, or for a variable-refresh panel the top of its range
  bool ownClock = true;
  std::string source;
  if (request.rate.isFixed()) {
    period = render::kNanosecondsPerSecond / request.rate.hertz;
    source = "the rate asked for, " + std::to_string(request.rate.hertz) + " a second, on the program's own clock";
  } else if (compositor.valid) {
    // Windows proper: a compositor period that is not the display mode's (DWM's drifts in full screen, 2026-12-09) is not what the pictures show; the mode is.
    if (modeOverrides(request, compositor)) {
      auto mode = pacingForMode(compositor.modePeriod);
      if (mode.ok()) {
        mode.value.description += " (the compositor reports " + std::to_string(compositor.period) + " ns)";
        return mode;
      }
    }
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
