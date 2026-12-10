#include "host/display_change.h"

#include <string>
#include <utility>
#include <vector>

namespace kamata::host {

namespace {

constexpr std::uint32_t bitOf(DisplayEvent event) { return 1u << static_cast<unsigned>(event); }

rhi::PresentMode presentMode(Presentation presentation) {
  switch (presentation) {
    case Presentation::DisplaySync: return rhi::PresentMode::Sync;
    case Presentation::OwnClock: return rhi::PresentMode::NoSync;
    case Presentation::OwnClockTearing: return rhi::PresentMode::Tearing;
  }
  return rhi::PresentMode::Sync;
}

// The presenter's switch when a compositor's period is not the display's: the pacing the host falls back to, presented as it says.
render::RefreshFallback refreshFallbackOf(const PacingChoice& choice) {
  render::RefreshFallback fallback;
  fallback.pacing = choice.pacing;
  fallback.mode = presentMode(choice.presentation);
  fallback.earlyStart = choice.presentation == Presentation::OwnClock;
  return fallback;
}

}  // namespace

void DisplayChangeWatch::note(DisplayEvent event, std::uint64_t pictures) {
  pending_ = true;
  events_ |= bitOf(event);
  lastEventPicture_ = pictures;
}

std::uint32_t DisplayChangeWatch::take(std::uint64_t pictures) {
  if (!due(pictures)) return 0;
  const std::uint32_t events = events_;
  pending_ = false;
  events_ = 0;
  return events;
}

std::string describeDisplayEvents(std::uint32_t events) {
  std::string text;
  const auto add = [&](DisplayEvent event, const char* words) {
    if ((events & bitOf(event)) == 0) return;
    if (!text.empty()) text += ", ";
    text += words;
  };
  add(DisplayEvent::MovedToOtherDisplay, "moved to another display");
  add(DisplayEvent::ModeChanged, "mode or refresh changed");
  add(DisplayEvent::ScaleChanged, "scale changed");
  add(DisplayEvent::PacingChanged, "rate or variable refresh changed");
  return text;
}

core::Outcome<PresenterSetup> presenterSetupFor(const PacingRequest& request, const CompositorTiming& compositor, std::uint32_t displayLatency) {
  using Result = core::Outcome<PresenterSetup>;
  auto choice = choosePacingFor(request, compositor);
  if (!choice.ok()) return Result::failure(choice.error);
  PresenterSetup setup;
  setup.choice = std::move(choice.value);
  const PacingChoice& made = setup.choice;
  render::SwapchainPresenterConfig& config = setup.config;
  config.pacing = made.pacing;
  config.source = made.ownClock() ? render::TimingSource::Synthetic : render::TimingSource::Display;
  config.mode = presentMode(made.presentation);
  config.latencyPeriods = made.ownClock() ? 0 : displayLatency;   // a display-timed picture waits in the compositor; one on the own clock is not waited for
  config.unpaced = made.unpaced;
  config.earlyStart = made.presentation == Presentation::OwnClock;   // the swap chain's wait paces the loop there; a variable-refresh panel's tearing presents keep the clock's slots
  if (!made.ownClock()) {
    config.refreshFallback = refreshFallbackOf(fallbackPacing());   // the compositor's period is believed only while the pictures bear it out
    // Windows proper, a display mode that paces: when the compositor's period is wrong but the pictures are shown at the mode's refresh (DWM's drifts in full screen, 2026-12-09), the pacing `rate = <the mode's Hz>` gives
    // is the fallback, not 60 (render-present.md 5b). It has catch-up, as the mode's own-clock pacing always does (no check, no ladder: the machine's misses must not slow the game). Under Wine or Proton the grid says
    // nothing of the mode: the single 60 fallback. A mode whose pacing is the 60 fallback's own (a 60 Hz mode) adds nothing: no alternative.
    if (!request.underWine && compositor.modePeriod > 0) {
      const auto mode = pacingForMode(compositor.modePeriod);
      if (mode.ok() && !(mode.value.pacing.kind == render::PacingKind::Fixed && mode.value.pacing.framesPerTick == 1)) config.refreshFallback->ifMeasured = render::RefreshFallback::ExpectedRate{compositor.modePeriod, mode.value.pacing};
    }
    // A fixed display of 120 Hz or more whose pictures keep missing flips steps down to the even rates below it (render-present.md 5g). Windows proper only: under Wine or Proton the grid is not the display's
    // (5b), and its own measurements of missed flips are not these. `--rate`, `--vrr`, `--fast-forward` and the deterministic runs are own-clock or never get here.
    if (!request.underWine) {
      std::vector<render::Pacing> lower = lowerRates(made.pacing);
      if (!lower.empty()) config.rateLadder = render::RateLadder{std::move(lower), presentMode(Presentation::OwnClock), true, request.probeLadder ? render::RatePolicy::mac() : render::RatePolicy{}};
    }
  }
  return Result::success(std::move(setup));
}

DisplayRearm settleDisplayChange(DisplayChangeWatch& watch, std::uint64_t pictures, const PacingRequest& request, const CompositorTiming& compositor, std::uint32_t displayLatency) {
  DisplayRearm out;
  const std::uint32_t events = watch.take(pictures);
  if (events == 0) return out;
  const std::string head = "display: " + describeDisplayEvents(events) + " (picture " + std::to_string(pictures) + "): ";
  auto setup = presenterSetupFor(request, compositor, displayLatency);
  if (!setup.ok()) {
    out.kind = DisplayRearm::Kind::Kept;
    out.report = head + setup.error + "; the pacing in force is kept";
    return out;
  }
  out.kind = DisplayRearm::Kind::Apply;
  out.report = head + "pacing: " + setup.value.choice.description + ", " + describePictures(setup.value.choice.pacing) + ", a period of " + std::to_string(setup.value.choice.pacing.framePeriod) +
               " ns; the refresh check starts afresh";
  out.setup = std::move(setup.value);
  return out;
}

}  // namespace kamata::host
