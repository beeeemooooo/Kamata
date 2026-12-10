// The output policies of the windowed run (K10 B6; register D2001 and D80): what a change of the display under the window does to the pacing (events in, re-armed pacing out), and how the picture follows
// the window's size. No window, no device: the events and the sizes are made up.
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "host/display_change.h"
#include "host/rate_choice.h"
#include "host/size_follow.h"

using namespace kamata;
using namespace kamata::host;

int g_failures = 0;

namespace {

constexpr std::uint32_t bit(DisplayEvent event) { return 1u << static_cast<unsigned>(event); }

// The burst of events a mode change makes is one change, applied once it has settled: not at the picture of the first event, not at each one.
void aBurstOfEventsIsOneChangeThatSettles() {
  DisplayChangeWatch watch;
  CHECK(!watch.pending() && !watch.due(1000) && watch.take(1000) == 0);
  watch.note(DisplayEvent::ModeChanged, 100);
  watch.note(DisplayEvent::ModeChanged, 100);
  watch.note(DisplayEvent::ScaleChanged, 101);
  CHECK(watch.pending() && !watch.due(101) && !watch.due(101 + DisplayChangeWatch::kSettlePictures - 1));
  CHECK(watch.take(102) == 0 && watch.pending());                   // not settled: nothing is taken, nothing is lost
  watch.note(DisplayEvent::MovedToOtherDisplay, 103);               // a late event moves the settling on
  CHECK(!watch.due(103 + DisplayChangeWatch::kSettlePictures - 1));
  CHECK(watch.due(103 + DisplayChangeWatch::kSettlePictures));
  const std::uint32_t events = watch.take(103 + DisplayChangeWatch::kSettlePictures);
  CHECK(events == (bit(DisplayEvent::ModeChanged) | bit(DisplayEvent::ScaleChanged) | bit(DisplayEvent::MovedToOtherDisplay)));
  CHECK(!watch.pending() && watch.take(10'000) == 0);               // taken once
  CHECK(describeDisplayEvents(events) == "moved to another display, mode or refresh changed, scale changed");
  CHECK(describeDisplayEvents(bit(DisplayEvent::ModeChanged)) == "mode or refresh changed" && describeDisplayEvents(0).empty());
}

// The window goes from a 60 Hz display to a 144 Hz one: the pacing is chosen again from the new period, the presenter's configuration is a new one's (display timing, in sync, the refresh check armed),
// with the options' display latency.
void movingToAFasterDisplayRepicksThePacing() {
  const PacingRequest request{RateChoice(), false, false, false};
  const auto first = presenterSetupFor(request, {true, 16'666'667}, 2);
  const auto second = presenterSetupFor(request, {true, 6'944'444}, 2);
  CHECK(first.ok() && second.ok());
  CHECK(first.value.choice.pacing.kind == render::PacingKind::Fixed && second.value.choice.pacing.kind == render::PacingKind::Accumulated);
  CHECK(first.value.config.pacing.framePeriod == 16'666'667 && second.value.config.pacing.framePeriod == 6'944'444);
  for (const auto* setup : {&first, &second}) {
    const render::SwapchainPresenterConfig& config = setup->value.config;
    CHECK(config.source == render::TimingSource::Display && config.mode == rhi::PresentMode::Sync && config.latencyPeriods == 2 && !config.earlyStart && !config.unpaced);
    CHECK(config.refreshFallback.has_value() && config.refreshFallback->mode == rhi::PresentMode::NoSync && config.refreshFallback->pacing.catchUp);   // the check is armed, with the 60 fallback
  }
}

// The rate ladder (render-present.md 5g) is set for the display-timed pacing of a fixed display of 120 Hz or more and for nothing else: not a rate asked for, `--vrr`, uncapped, fast-forward, a display
// at 60 Hz or whose rate is not a multiple of 60, a display that gives no timing, nor under Wine or Proton.
void theRateLadderIsSetOnlyForADisplayTimedMultipleOfSixty() {
  const PacingRequest display{RateChoice(), false, false, false};
  const auto at240 = presenterSetupFor(display, {true, 4'166'667}, 2);
  CHECK(at240.ok() && at240.value.config.rateLadder.has_value());
  const render::RateLadder& ladder = *at240.value.config.rateLadder;
  CHECK(ladder.lower.size() == 2 && ladder.lower[0].framesPerTick == 2 && ladder.lower[1].framesPerTick == 1 && ladder.mode == rhi::PresentMode::NoSync && ladder.earlyStart);
  CHECK(presenterSetupFor(display, {true, 8'333'333}, 2).value.config.rateLadder->lower.size() == 1);
  // The policy: Windows' cost rule unless the request says the ladder probes (the Mac: `live::ladderProbesFor(Metal)`), then `RatePolicy::mac`.
  CHECK(ladder.policy == render::RatePolicy{} && !ladder.policy.probe);
  PacingRequest mac = display;
  mac.probeLadder = true;
  const auto macSetup = presenterSetupFor(mac, {true, 8'333'333}, 2);
  CHECK(macSetup.ok() && macSetup.value.config.rateLadder.has_value() && macSetup.value.config.rateLadder->policy == render::RatePolicy::mac() && macSetup.value.config.rateLadder->policy.probe);
  for (const core::Nanoseconds period : {16'666'667, 6'944'444, 6'060'606}) CHECK(!presenterSetupFor(display, {true, period}, 2).value.config.rateLadder.has_value());   // 60, 144, 165 Hz
  CHECK(!presenterSetupFor(display, {false, 0}, 2).value.config.rateLadder.has_value());
  for (const PacingRequest& other : {PacingRequest{RateChoice(240), false, false, false}, PacingRequest{RateChoice(), true, false, true}, PacingRequest{RateChoice::uncapped(), false, false, true},
                                     PacingRequest{RateChoice(), false, true, true}, PacingRequest{RateChoice(), false, false, false, true}}) {
    const auto setup = presenterSetupFor(other, {true, 4'166'667}, 2);
    CHECK(setup.ok() && !setup.value.config.rateLadder.has_value());
  }
}

// A rate that was asked for does not follow the display: the own clock, no refresh check (nothing to doubt), the same pacing on any display; uncapped survives the move; a display that gives no timing is
// the 60 on the own clock; a display below 60 Hz is the fallback.
void aRateAskedForSurvivesAMoveAndABlindDisplayFallsBack() {
  const PacingRequest fixed{RateChoice(90), false, false, false};
  const auto a = presenterSetupFor(fixed, {true, 16'666'667}, 0), b = presenterSetupFor(fixed, {true, 4'166'667}, 0);
  CHECK(a.ok() && b.ok() && a.value.config.pacing.framePeriod == b.value.config.pacing.framePeriod && a.value.config.source == render::TimingSource::Synthetic && !a.value.config.refreshFallback);
  const PacingRequest uncapped{RateChoice::uncapped(), false, false, true};
  const auto u = presenterSetupFor(uncapped, {true, 4'166'667}, 0), v = presenterSetupFor(uncapped, {true, 16'666'667}, 0);
  CHECK(u.ok() && v.ok() && u.value.config.pacing.kind == render::PacingKind::Uncapped && v.value.config.pacing.kind == render::PacingKind::Uncapped && u.value.config.mode == rhi::PresentMode::Tearing);
  const PacingRequest display{RateChoice(), false, false, false};
  const auto blind = presenterSetupFor(display, {false, 0}, 2);
  CHECK(blind.ok() && blind.value.config.source == render::TimingSource::Synthetic && blind.value.config.latencyPeriods == 0 && !blind.value.config.refreshFallback);
  const auto slow = presenterSetupFor(display, {true, 40'000'000}, 2);
  CHECK(slow.ok() && slow.value.choice.pacing.catchUp && slow.value.config.source == render::TimingSource::Synthetic);
  const PacingRequest vrr{RateChoice(), true, false, true};
  CHECK(!presenterSetupFor(vrr, {true, 40'000'000}, 0).ok());   // a refusal comes back as a failure, for the host to keep the pacing in force
}

// The display mode's refresh reaches the choice (render-present.md 5b, owner 2026-12-09: 240 Hz in full screen, DWM's period drifting to 5'000'100): a compositor that agrees with the mode is believed, with the mode's
// pacing as the presenter's alternative to 60; one that is more than 2 % off loses to the mode, on the own clock at the mode's period; Wine and Proton know nothing of modes; no mode, as before.
void theDisplayModeChecksTheCompositorOnWindows() {
  const PacingRequest display{RateChoice(), false, false, false};
  // Agreeing: display-timed, the fallback has the alternative at the mode's period (Fixed 4 a tick, own clock), the generic one is the 60.
  const auto agree = presenterSetupFor(display, {true, 4'166'700, 4'166'667}, 2);
  CHECK(agree.ok() && agree.value.config.source == render::TimingSource::Display && agree.value.config.refreshFallback.has_value());
  const render::RefreshFallback& fallback = *agree.value.config.refreshFallback;
  CHECK(fallback.pacing.framePeriod == 16'666'667 && fallback.ifMeasured.has_value() && fallback.ifMeasured->period == 4'166'667);
  CHECK(fallback.ifMeasured->pacing.kind == render::PacingKind::Fixed && fallback.ifMeasured->pacing.framesPerTick == 4 && fallback.ifMeasured->pacing.framePeriod == 4'166'667 && fallback.ifMeasured->pacing.catchUp);   // always with catch-up: no check, no ladder
  const auto agree144 = presenterSetupFor(display, {true, 6'944'444, 6'944'444}, 2);
  CHECK(agree144.ok() && agree144.value.config.refreshFallback->ifMeasured.has_value() && agree144.value.config.refreshFallback->ifMeasured->pacing.kind == render::PacingKind::Accumulated &&
        agree144.value.config.refreshFallback->ifMeasured->pacing.catchUp);
  // A mode below 60 Hz paces nothing: no alternative.
  CHECK(!presenterSetupFor(display, {true, 16'666'667, 40'000'000}, 2).value.config.refreshFallback->ifMeasured.has_value());
  // Disagreeing: the mode wins, on the own clock, with no refresh check and no ladder.
  const auto drift = presenterSetupFor(display, {true, 5'000'100, 4'166'667}, 2);
  CHECK(drift.ok() && drift.value.choice.ownClock() && drift.value.choice.presentation == Presentation::OwnClock);
  CHECK(drift.value.choice.pacing.kind == render::PacingKind::Fixed && drift.value.choice.pacing.framesPerTick == 4 && drift.value.choice.pacing.framePeriod == 4'166'667);
  CHECK(drift.value.config.source == render::TimingSource::Synthetic && drift.value.config.mode == rhi::PresentMode::NoSync && drift.value.config.earlyStart);
  CHECK(!drift.value.config.refreshFallback.has_value() && !drift.value.config.rateLadder.has_value());
  CHECK(drift.value.choice.description.find("display mode") != std::string::npos && drift.value.choice.description.find("5000100") != std::string::npos);
  // Within 2 % is believed: 4'166'667 against 4'250'000 (2.0 %: not more) stays display-timed.
  CHECK(presenterSetupFor(display, {true, 4'250'000, 4'166'667}, 2).value.config.source == render::TimingSource::Display);
  // Wine and Proton: no alternative and no mode override.
  PacingRequest wine = display;
  wine.underWine = true;
  const auto underWine = presenterSetupFor(wine, {true, 5'000'100, 4'166'667}, 2);
  CHECK(underWine.ok() && underWine.value.config.pacing.framePeriod == 5'000'100 && underWine.value.choice.description.find("display mode") == std::string::npos);   // (the own clock of an Accumulated rate there, at the grid's period)
  const auto wineAgrees = presenterSetupFor(wine, {true, 4'166'700, 4'166'667}, 2);   // display-timed under Wine: the single 60 fallback
  CHECK(wineAgrees.ok() && wineAgrees.value.config.refreshFallback.has_value() && !wineAgrees.value.config.refreshFallback->ifMeasured.has_value());
  // No mode known: exactly as before.
  const auto unknown = presenterSetupFor(display, {true, 5'000'100, 0}, 2);
  CHECK(unknown.ok() && unknown.value.config.source == render::TimingSource::Display && unknown.value.config.pacing.framePeriod == 5'000'100 && !unknown.value.config.refreshFallback->ifMeasured.has_value());
  // A variable-refresh panel is not the mode's business either: no override.
  const PacingRequest vrrRequest{RateChoice(), true, false, true};
  const auto vrrDrift = presenterSetupFor(vrrRequest, {true, 5'000'100, 4'166'667}, 2);
  CHECK(vrrDrift.ok() && vrrDrift.value.choice.description.find("display mode") == std::string::npos);
  // A 60 Hz mode adds nothing to the 60 fallback: no alternative.
  const auto at60 = presenterSetupFor(display, {true, 16'666'667, 16'666'667}, 2);
  CHECK(at60.ok() && at60.value.config.refreshFallback.has_value() && !at60.value.config.refreshFallback->ifMeasured.has_value());
  // The mode's pacing is the one `rate = <the mode's Hz>` gives (kind, pictures to a tick, presentation), and always with catch-up (no check, no ladder, so a machine that misses the mode still gets 60 ticks a second).
  for (const std::uint32_t hertz : {60u, 120u, 144u, 165u, 240u}) {
    const core::Nanoseconds period = (1'000'000'000 + hertz / 2) / hertz;
    const auto byMode = pacingForMode(period);
    const auto byRate = choosePacingFor(PacingRequest{RateChoice(hertz), false, false, false}, {true, period});
    CHECK(byMode.ok() && byRate.ok());
    CHECK(byMode.value.pacing.kind == byRate.value.pacing.kind && byMode.value.pacing.framesPerTick == byRate.value.pacing.framesPerTick && byMode.value.presentation == byRate.value.presentation);
    CHECK(byMode.value.pacing.catchUp);
  }
  // A rate asked for is not the mode's business.
  CHECK(presenterSetupFor(PacingRequest{RateChoice(90), false, false, false}, {true, 5'000'100, 4'166'667}, 0).value.config.pacing.framePeriod == 11'111'111);
}

// The whole decision a settled change makes (`settleDisplayChange`,what `WindowHost` runs after the size is followed): nothing before it has settled (and the events stay), an apply with the new display's
// pacing and the line to print, a refusal that consumes the events and keeps the pacing, and an empty watch gives nothing.
void aSettledChangeIsAppliedOrRefusedOnce() {
  const PacingRequest request{RateChoice(), false, false, false};
  DisplayChangeWatch watch;
  CHECK(settleDisplayChange(watch, 50, request, {true, 16'666'667}, 2).kind == DisplayRearm::Kind::None);   // nothing noted
  watch.note(DisplayEvent::MovedToOtherDisplay, 100);
  CHECK(settleDisplayChange(watch, 101, request, {true, 6'944'444}, 2).kind == DisplayRearm::Kind::None && watch.pending());   // not settled: the events stay
  const DisplayRearm moved = settleDisplayChange(watch, 100 + DisplayChangeWatch::kSettlePictures, request, {true, 6'944'444}, 2);
  CHECK(moved.kind == DisplayRearm::Kind::Apply && moved.setup.config.pacing.framePeriod == 6'944'444 && !watch.pending());
  CHECK(moved.report.find("moved to another display") != std::string::npos && moved.report.find("6944444") != std::string::npos && moved.report.find("afresh") != std::string::npos);
  CHECK(settleDisplayChange(watch, 1000, request, {true, 6'944'444}, 2).kind == DisplayRearm::Kind::None);   // once
  const PacingRequest vrr{RateChoice(), true, false, true};
  watch.note(DisplayEvent::ModeChanged, 200);
  const DisplayRearm refused = settleDisplayChange(watch, 300, vrr, {true, 40'000'000}, 0);   // a display the options cannot use: kept, said, consumed
  CHECK(refused.kind == DisplayRearm::Kind::Kept && refused.report.find("kept") != std::string::npos && !watch.pending());
}

// SDL's scale and mode events that repeat what the display already was (they come at a window's creation and first sync) are no display change: only a value that differs from the last known one is, and
// it is then the new last known (`Window::pump` asks `LastKnown` with the value SDL stores).
void aRepeatedDisplayValueIsNoChange() {
  LastKnown<float> scale(1.25f);
  CHECK(!scale.changed(1.25f));   // the event at creation: the same scale
  CHECK(scale.changed(1.5f) && scale.last() == 1.5f);
  CHECK(!scale.changed(1.5f) && scale.changed(1.25f));
  scale.set(2.0f);   // the window moved to a display: its values are the ones to compare with
  CHECK(!scale.changed(2.0f));

  LastKnown<DisplayModeValue> mode(DisplayModeValue{1280, 800, 60.0f, 1.0f});
  CHECK(!mode.changed(DisplayModeValue{1280, 800, 60.0f, 1.0f}));
  CHECK(mode.changed(DisplayModeValue{1280, 800, 90.0f, 1.0f}));   // the rate alone
  CHECK(mode.changed(DisplayModeValue{1920, 1080, 90.0f, 1.0f}) && mode.changed(DisplayModeValue{1920, 1080, 90.0f, 2.0f}));   // the size, the density
}

// The window's filter over made-up reads (what `Window` does over SDL): seeded with the display at the start, so SDL's creation events that repeat it give nothing; a real change gives its event once; the move
// to another display is itself the event and reseeds, so the values that came with the move are no changes of their own.
class MadeUpReads final : public DisplayReads {
 public:
  float windowScale() const override { return window; }
  float contentScale() const override { return content; }
  DisplayModeValue currentMode() const override { return current; }
  DisplayModeValue desktopMode() const override { return desktop; }
  float window = 1.0f, content = 1.0f;
  DisplayModeValue current{1280, 800, 60.0f, 1.0f}, desktop{1280, 800, 60.0f, 1.0f};
};

void theFilterTellsARepeatFromAChange() {
  MadeUpReads reads;
  reads.window = reads.content = 1.5f;
  DisplayEventFilter filter(reads);   // seeded from the reads
  CHECK(!filter.windowScaleEvent() && !filter.contentScaleEvent() && !filter.currentModeEvent() && !filter.desktopModeEvent());   // SDL's events at creation
  reads.window = 2.0f;
  CHECK(filter.windowScaleEvent() == DisplayEvent::ScaleChanged && !filter.windowScaleEvent());   // once
  CHECK(!filter.contentScaleEvent());   // the display's own scale did not move
  reads.content = 2.0f;
  CHECK(filter.contentScaleEvent() == DisplayEvent::ScaleChanged);
  reads.current.refreshRate = 90.0f;
  CHECK(filter.currentModeEvent() == DisplayEvent::ModeChanged && !filter.desktopModeEvent() && !filter.currentModeEvent());
  reads.desktop = {1920, 1080, 60.0f, 1.0f};
  CHECK(filter.desktopModeEvent() == DisplayEvent::ModeChanged);
  // The window moves to a display with another scale and mode: the move is the event; what came with it is the new known state.
  reads.window = reads.content = 1.0f;
  reads.current = reads.desktop = {2560, 1440, 144.0f, 1.0f};
  CHECK(filter.movedToOtherDisplay() == DisplayEvent::MovedToOtherDisplay);
  CHECK(!filter.windowScaleEvent() && !filter.contentScaleEvent() && !filter.currentModeEvent() && !filter.desktopModeEvent());
  reads.current.refreshRate = 120.0f;   // and a change after it is one
  CHECK(filter.currentModeEvent() == DisplayEvent::ModeChanged);
}

// The window's size is followed picture by picture: nothing when it is the picture's, a resize when it is not, nothing to draw while it has no pixels, and the swap chain is checked after a resize.
void theSizeIsFollowed() {
  CHECK(decideSizeFollow(1280, 720, 1280, 720).kind == SizeKind::Unchanged);
  const SizeFollow resized = decideSizeFollow(1920, 1080, 1280, 720);
  CHECK(resized.kind == SizeKind::Resized && resized.width == 1920 && resized.height == 1080);
  CHECK(decideSizeFollow(1280, 1080, 1280, 720).kind == SizeKind::Resized && decideSizeFollow(1920, 720, 1280, 720).kind == SizeKind::Resized);   // either side
  CHECK(decideSizeFollow(0, 0, 1280, 720).kind == SizeKind::Minimised && decideSizeFollow(0, 720, 1280, 720).kind == SizeKind::Minimised && decideSizeFollow(1280, 0, 1280, 720).kind == SizeKind::Minimised);
  CHECK(decideSizeFollow(0, 0, 0, 0).kind == SizeKind::Minimised);   // minimised wins even when the picture is nothing
  CHECK(decideSizeFollow(1, 1, 1280, 720).kind == SizeKind::Resized);   // the smallest window is a size, not a minimise
  CHECK(checkChainFollowed(640, 360, 640, 360).ok());
  const core::Status refused = checkChainFollowed(1280, 720, 640, 360);
  CHECK(!refused.ok() && refused.error.find("1280x720") != std::string::npos && refused.error.find("640x360") != std::string::npos);
}

// `--resize-at`: once, at the first picture at or after the number, and never without one.
void theScheduledResizeComesOnce() {
  ScheduledResize none{std::nullopt};
  CHECK(!none.due(0) && !none.due(100));
  ScheduledResize at{ResizeAt{5, 640, 360}};
  CHECK(!at.due(0) && !at.due(4));
  const auto now = at.due(7);   // the loop may skip a number (a suspended or minimised stretch)
  CHECK(now && now->width == 640 && now->height == 360 && now->afterPictures == 5);
  CHECK(!at.due(7) && !at.due(8) && !at.due(1000));
  ScheduledResize zero{ResizeAt{0, 800, 600}};
  CHECK(zero.due(0).has_value() && !zero.due(1).has_value());
}

}  // namespace

int main() {
  aBurstOfEventsIsOneChangeThatSettles();
  movingToAFasterDisplayRepicksThePacing();
  theRateLadderIsSetOnlyForADisplayTimedMultipleOfSixty();
  aRateAskedForSurvivesAMoveAndABlindDisplayFallsBack();
  theDisplayModeChecksTheCompositorOnWindows();
  aSettledChangeIsAppliedOrRefusedOnce();
  aRepeatedDisplayValueIsNoChange();
  theFilterTellsARepeatFromAChange();
  theSizeIsFollowed();
  theScheduledResizeComesOnce();
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
