// The own-pacer presenter over a swap chain (src/render/present/swapchain_presenter.h), on a fake swap chain and a fake clock: no device, no window. The fake chain's latency
// wait returns just after each refresh of a grid the test chooses, as a real one does; what each check protects is stated at it.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <stdexcept>
#include <vector>

#include "check.h"
#include "core/clock.h"
#include "render/present/plan/pacer.h"
#include "render/present/plan/refresh_snap.h"
#include "render/present/swapchain_presenter.h"
#include "rhi/error.h"

using namespace kamata::render;
namespace rhi = kamata::rhi;
namespace core = kamata::core;

namespace {

// A clock that moves only when the presenter sleeps (or the fake swap chain's wait moves it).
class FakeClock final : public core::WaitingClock {
 public:
  core::Nanoseconds now() const override { return now_; }
  void sleepUntil(core::Nanoseconds time) override {
    if (time > now_) now_ = time + (sleeps % 2 == 1 ? overshoot : 0);   // a real sleep wakes a little late, now and then
    ++sleeps;
  }
  core::Nanoseconds overshoot = 0;
  void set(core::Nanoseconds time) { now_ = time; }
  int sleeps = 0;

 private:
  core::Nanoseconds now_ = 0;
};

class StubTexture final : public rhi::Texture {
 public:
  uint64_t allocatedBytes() const override { return 0; }
};

// The compositor's grid: refreshes at `vblank + k * period`. `waitForFrame` is what the latency object does: it returns a little after the next refresh (the previous picture
// flipped). `valid` false is a window the compositor says nothing about.
class FakeSwapchain final : public rhi::Swapchain {
 public:
  FakeSwapchain(FakeClock& clock, core::Nanoseconds period) : clock_(clock), period_(period) {}

  uint32_t width() const override { return 64; }
  uint32_t height() const override { return 64; }
  bool tearingAvailable() const override { return false; }
  bool waitForFrame(uint32_t) override {
    ++waits;
    if (timeoutNext) return false;
    if (fixedWait > 0) {   // a GPU-bound run: the picture is done (and the wait returns) this long after the last one's start, on no grid
      clock_.set(clock_.now() + fixedWait);
      return true;
    }
    if (valid && movesClock) clock_.set(realTiming().nextRefreshAfter(clock_.now()) + startOffset + (startJitter ? startJitter(waits) : 0));   // 0.5 ms after the refresh the last picture flipped at
    return true;
  }
  rhi::Texture* backBuffer() override { return &buffer_; }
  rhi::PresentStatus present(rhi::PresentMode mode, const rhi::PresentPlan* plan) override {
    plans.push_back(plan != nullptr ? *plan : rhi::PresentPlan{UINT64_MAX, -1});
    modes.push_back(mode);
    return occludedNext ? rhi::PresentStatus::Occluded : rhi::PresentStatus::Shown;
  }
  void resize(uint32_t, uint32_t) override {}
  rhi::DisplayTiming displayTiming() override { return timing(); }

  rhi::DisplayTiming timing() const {
    rhi::DisplayTiming t;
    t.valid = valid;
    t.refreshNs = 1'000'000;
    t.refreshPeriodNs = period_;
    return t;
  }

  // The grid the pictures really flip on, when the compositor reports another period (a session that states its fastest mode while the panel runs slower).
  rhi::DisplayTiming realTiming() const {
    rhi::DisplayTiming t = timing();
    if (realPeriod != 0) t.refreshPeriodNs = realPeriod;
    t.refreshNs += realPhase;
    return t;
  }

  void moveToDisplay(core::Nanoseconds reported, core::Nanoseconds real = 0) {   // the window is now on a display that reports `reported` and (when it is another) flips every `real`
    period_ = reported;
    realPeriod = real;
  }

  core::Nanoseconds realPeriod = 0;   // 0: the reported period is the real one
  core::Nanoseconds realPhase = 0;    // the real refreshes are this much after the reported grid's (a synthetic grid has any phase against the flips)
  core::Nanoseconds startOffset = 500'000;                    // how long after the real refresh the wait returns
  std::function<core::Nanoseconds(int)> startJitter;          // added to it, by the number of the wait: a start that moves about
  bool valid = true, occludedNext = false, timeoutNext = false;
  bool movesClock = true;   // the latency wait takes time up to the next refresh (a swap chain that is shown); off: it returns at once
  core::Nanoseconds fixedWait = 0;   // set: the wait takes this long whatever the grid (a display that flips when a late picture is done), before anything else
  int waits = 0;
  std::vector<rhi::PresentMode> modes;
  std::vector<rhi::PresentPlan> plans;   // what each present was told (picture UINT64_MAX: no plan was given)

 private:
  FakeClock& clock_;
  core::Nanoseconds period_;
  StubTexture buffer_;
};

SwapchainPresenterConfig displayConfig(core::Nanoseconds period) {
  SwapchainPresenterConfig config;
  const auto pacing = choosePacing({period, false, 0});
  CHECK(pacing.ok());
  config.pacing = pacing.value;
  return config;
}

// At 240 Hz the compositor's grid gives the display times: the tick before every fourth picture, alpha 0, 1/4, 2/4, 3/4, each picture predicted one period after the last, none
// dropped, and every present asked for in the mode the config says. A presenter that took the clock for the display time, or stepped a tick for each picture, fails here.
// `--latency` is the prediction only (K13 re-review item 1): with two compositor periods the picture's display time moves two periods past the next refresh, and the plan the swap chain is told does not move at all.
void latencyDoesNotHoldPictures() {
  for (const std::uint32_t latency : {0u, 2u, 8u}) {
    FakeClock clock;
    FakeSwapchain chain(clock, 4'166'667);
    SwapchainPresenterConfig config = displayConfig(4'166'667);
    config.latencyPeriods = latency;
    SwapchainPresenter presenter(chain, clock, config);
    for (std::uint32_t picture = 0; picture < 8; ++picture) {
      const FrameTiming timing = presenter.beginFrame();
      presenter.endFrame();
      CHECK(chain.plans.back().displayNs == timing.display - static_cast<core::Nanoseconds>(latency) * 4'166'667 + 4'166'667);
    }
  }
}

void aFixedDisplayGivesTheTable() {
  FakeClock clock;
  FakeSwapchain chain(clock, 4'166'667);
  SwapchainPresenter presenter(chain, clock, displayConfig(4'166'667));
  const float table[4] = {0.0f, 0.25f, 0.5f, 0.75f};
  core::Nanoseconds last = 0;
  for (std::uint32_t picture = 0; picture < 16; ++picture) {
    const FrameTiming timing = presenter.beginFrame();
    CHECK(timing.frame == picture);
    CHECK(timing.ticks == (picture % 4 == 0 ? 1u : 0u));
    CHECK(timing.alpha == table[picture % 4]);
    CHECK(timing.dropped == 0);
    if (picture > 0) CHECK(timing.display - last == 4'166'667);
    last = timing.display;
    CHECK(&presenter.target() == chain.backBuffer());
    presenter.endFrame();
    CHECK(chain.plans.size() == picture + 1u && chain.plans.back().picture == picture && chain.plans.back().displayNs == timing.display + 4'166'667);   // the plan the swap chain is told: this picture, planned a refresh after the next one (kPresentLeadPeriods)
  }
  CHECK(chain.waits == 16 && chain.modes.size() == 16 && chain.modes[0] == rhi::PresentMode::Sync);
  CHECK(presenter.pictures() == 16 && presenter.syntheticPictures() == 0 && presenter.latencyTimeouts() == 0);
  CHECK(clock.sleeps == 0);   // the swap chain's own wait paced it
}

// 144 Hz is an accumulated pacing: a tick for some pictures and not others, never two (PLAN 6.3), and sixty ticks in a second of pictures.
void anUnevenDisplayAccumulates() {
  FakeClock clock;
  const core::Nanoseconds period = 6'944'444;   // 144 Hz
  FakeSwapchain chain(clock, period);
  SwapchainPresenter presenter(chain, clock, displayConfig(period));
  int ticks = 0;
  for (int picture = 0; picture < 144; ++picture) {
    const FrameTiming timing = presenter.beginFrame();
    if (timing.ticks) ++ticks;
    CHECK(timing.dropped == 0);
    presenter.endFrame();
  }
  CHECK(ticks >= 59 && ticks <= 61);
}

// A window the compositor says nothing about is timed on the presenter's own clock: one period after the last picture, slept for (never spun), the pictures counted as such.
void noDisplayTimingFallsBackToTheClock() {
  FakeClock clock;
  FakeSwapchain chain(clock, 16'666'667);
  chain.valid = false;
  SwapchainPresenter presenter(chain, clock, displayConfig(16'666'667));
  core::Nanoseconds last = 0;
  for (int picture = 0; picture < 10; ++picture) {
    const FrameTiming timing = presenter.beginFrame();
    CHECK(timing.ticks);   // 60 Hz: a tick for every picture
    if (picture > 0) CHECK(timing.display - last == 16'666'667);
    last = timing.display;
    CHECK(clock.now() >= timing.display);   // it waited for the picture's time
    presenter.endFrame();
  }
  CHECK(presenter.syntheticPictures() == 10 && clock.sleeps == 10);
}

// A rate asked for is the presenter's own timeline even when the compositor has a grid; and a stall of three and a half periods loses pictures to the pacer (it counts them) and
// moves the timeline on by whole periods, so the grid never slips.
void aRateAskedForRunsOnTheTimelineAndAStallDropsPictures() {
  FakeClock clock;
  FakeSwapchain chain(clock, 4'166'667);   // a 240 Hz grid that is not looked at
  chain.movesClock = false;
  SwapchainPresenterConfig config;
  config.pacing = fixedPacing(2);          // 120 a second
  config.source = TimingSource::Synthetic;
  SwapchainPresenter presenter(chain, clock, config);
  const core::Nanoseconds period = config.pacing.framePeriod;
  FrameTiming timing = presenter.beginFrame();
  presenter.endFrame();
  const core::Nanoseconds first = timing.display;
  timing = presenter.beginFrame();
  CHECK(timing.display - first == period && timing.dropped == 0);
  presenter.endFrame();
  clock.set(timing.display + period * 7 / 2);   // the loop stalled
  timing = presenter.beginFrame();
  presenter.endFrame();
  CHECK(timing.dropped == 3);
  CHECK((timing.display - first) % period == 0);   // still on the grid
  timing = presenter.beginFrame();
  CHECK(timing.dropped == 0);
  CHECK(presenter.syntheticPictures() == 4);
}

// An unpaced presenter (`--fast-forward`) never waits after its first picture and a slow picture is no stall: each picture is one period on, none dropped, one tick a picture, and the clock
// is only read. A presenter that slept for the timeline, or jumped over a stall as the paced one does, fails here.
void anUnpacedTimelineNeverSleepsAndNeverJumpsAStall() {
  FakeClock clock;
  FakeSwapchain chain(clock, 4'166'667);
  chain.movesClock = false;
  SwapchainPresenterConfig config;
  config.pacing = fixedPacing(1);
  config.source = TimingSource::Synthetic;
  config.unpaced = true;
  SwapchainPresenter presenter(chain, clock, config);
  const core::Nanoseconds period = config.pacing.framePeriod;
  FrameTiming timing = presenter.beginFrame();   // the first picture starts the timeline (it may wait)
  presenter.endFrame();
  const int sleepsAfterFirst = clock.sleeps;
  core::Nanoseconds last = timing.display;
  for (int picture = 0; picture < 5; ++picture) {
    if (picture == 2) clock.set(clock.now() + period * 20);   // a slow picture: twenty periods of wall time
    timing = presenter.beginFrame();
    presenter.endFrame();
    CHECK(timing.display - last == period && timing.dropped == 0 && timing.ticks == 1);
    last = timing.display;
  }
  CHECK(clock.sleeps == sleepsAfterFirst);
}

// An uncapped presenter (K10 F1, `--rate uncapped`) times each picture by the clock at its start: the display time is `now`, it never sleeps on a shown window, a slow picture is no stall and
// drops nothing (two ticks never in a picture: the time a picture counts is one tick at most), and after an occluded present (which returns at once) it sleeps one tick and does not spin. A
// presenter that kept a grid of periods, or slept for a slot, fails here.
void anUncappedTimelineIsTheClockAndSleepsOnlyWhenOccluded() {
  FakeClock clock;
  FakeSwapchain chain(clock, 4'166'667);
  chain.movesClock = false;
  SwapchainPresenterConfig config;
  config.pacing = uncappedPacing();
  config.source = TimingSource::Synthetic;
  SwapchainPresenter presenter(chain, clock, config);
  clock.set(5'000'000);
  std::uint32_t ticks = 0;
  for (const core::Nanoseconds drawTime : {1'000'000, 2'500'000, 300'000'000, 1'200'000, 16'000'000}) {   // the picture's own time on the clock; one is a 0.3 s stall
    const core::Nanoseconds start = clock.now();
    const FrameTiming timing = presenter.beginFrame();
    CHECK(timing.display == start && timing.dropped == 0 && timing.ticks <= 1 && timing.alpha >= 0.0f && timing.alpha <= 1.0f);
    ticks += timing.ticks;
    presenter.endFrame();
    clock.set(clock.now() + drawTime);
  }
  CHECK(clock.sleeps == 0 && ticks >= 2 && ticks <= 4);   // the first picture, the stall's, and the pictures that crossed a tick
  chain.occludedNext = true;
  presenter.beginFrame();
  presenter.endFrame();
  chain.occludedNext = false;
  const core::Nanoseconds before = clock.now();
  presenter.beginFrame();
  CHECK(clock.sleeps == 1 && clock.now() - before == kNanosecondsPerSecond / kTicksPerSecond);
}

// A present the system took and showed nothing of (an occluded window) returns at once: the next picture is timed on the clock, so the loop sleeps and does not spin; when the
// window is shown again the compositor's grid is used again.
void anOccludedPresentSleepsInsteadOfSpinning() {
  FakeClock clock;
  FakeSwapchain chain(clock, 16'666'667);
  SwapchainPresenter presenter(chain, clock, displayConfig(16'666'667));
  presenter.beginFrame();
  chain.occludedNext = true;
  presenter.endFrame();
  CHECK(presenter.occludedPresents() == 1);
  const int sleepsBefore = clock.sleeps;
  const core::Nanoseconds before = clock.now();
  const FrameTiming timing = presenter.beginFrame();
  CHECK(clock.sleeps == sleepsBefore + 1 && clock.now() > before && clock.now() >= timing.display);
  CHECK(presenter.syntheticPictures() == 1);
  chain.occludedNext = false;
  presenter.endFrame();
  presenter.beginFrame();
  CHECK(presenter.syntheticPictures() == 1);   // shown again: the grid's time
}

// A latency wait that times out is counted and the picture goes on; a change of pacing restarts the pacer at a tick (the picture count goes on); a config with no period is refused.
void timeoutsAreCountedAndAChangeOfPacingRestartsATick() {
  FakeClock clock;
  FakeSwapchain chain(clock, 4'166'667);
  SwapchainPresenter presenter(chain, clock, displayConfig(4'166'667));
  presenter.beginFrame();
  presenter.endFrame();
  chain.timeoutNext = true;
  presenter.beginFrame();
  chain.timeoutNext = false;
  CHECK(presenter.latencyTimeouts() == 1);
  presenter.endFrame();
  presenter.beginFrame();   // the third picture of a tick of four
  presenter.endFrame();
  presenter.changePacing(fixedPacing(1));
  const FrameTiming timing = presenter.beginFrame();
  CHECK(timing.ticks && timing.frame == 3);

  bool refused = false;
  try {
    SwapchainPresenterConfig none;
    none.pacing.framePeriod = 0;
    SwapchainPresenter broken(chain, clock, none);
  } catch (const std::invalid_argument&) {
    refused = true;
  }
  CHECK(refused);
}

// What a run of pictures came to: the pictures, the ticks stepped for them, the pictures dropped, and what the presenter told (the events, in order).
struct RunTotals {
  std::uint64_t pictures = 0, ticks = 0, dropped = 0;
  std::vector<PacingEventKind> events;
};

// Pictures on `presenter` until `duration` of the fake clock has passed, each with `work` of CPU time; `before` is called with the picture's number before its beginFrame.
template <class Before>
RunTotals runFor(SwapchainPresenter& presenter, FakeClock& clock, core::Nanoseconds duration, core::Nanoseconds work, Before before) {
  RunTotals totals;
  const core::Nanoseconds start = clock.now();
  for (std::uint64_t picture = 0; clock.now() - start < duration; ++picture) {
    before(picture);
    const FrameTiming timing = presenter.beginFrame();
    ++totals.pictures;
    totals.ticks += timing.ticks;
    totals.dropped += timing.dropped;
    if (timing.event.kind != PacingEventKind::None) totals.events.push_back(timing.event.kind);
    clock.set(clock.now() + work);
    presenter.endFrame();
  }
  return totals;
}
RunTotals runFor(SwapchainPresenter& presenter, FakeClock& clock, core::Nanoseconds duration, core::Nanoseconds work = 2'000'000) {
  return runFor(presenter, clock, duration, work, [](std::uint64_t) {});
}

constexpr core::Nanoseconds kSecond = 1'000'000'000;

// What the host falls back to (host::fallbackPacing): 60 a second on the own clock, not waiting for the vertical blank, the ticks of pictures the display cannot show caught up.
RefreshFallback aFallback(bool catchUp = true) {
  RefreshFallback fallback;
  fallback.pacing = fixedPacing(1);
  fallback.pacing.catchUp = catchUp;
  fallback.mode = rhi::PresentMode::NoSync;
  fallback.earlyStart = true;
  return fallback;
}

// On the program's own clock with the early start the swap chain's latency wait decides when a picture starts, one flip after the last: the frame is drawn at once, early in its period, whatever phase
// the clock's timeline has. Observed on the Steam Deck in game mode, where a timeline slept until its own slot put the present near the compositor's deadline and lost a period at a time. Here the
// timeline's first slot falls 5 ms before a flip and the pictures must still start 0.5 ms after a flip, 60 a second, none dropped. Without the early start (a variable-refresh panel's own clock) every
// picture starts on the timeline's own slot, 5 ms off the flip: a presenter that ignores the flag fails one of the two halves.
void anOwnClockPictureStartsWhenTheDisplayIsReady() {
  for (const bool early : {true, false}) {
    FakeClock clock;
    FakeSwapchain chain(clock, 16'666'667);
    SwapchainPresenterConfig config;
    config.pacing = fixedPacing(1);
    config.source = TimingSource::Synthetic;
    config.mode = rhi::PresentMode::NoSync;
    config.earlyStart = early;
    clock.set(11'666'667);   // 5 ms before a flip of the grid (1 ms + k periods)
    SwapchainPresenter presenter(chain, clock, config);
    const core::Nanoseconds period = config.pacing.framePeriod;
    chain.movesClock = false;   // the first picture has no flip to wait for: its start, and so the timeline's phase, is arbitrary
    std::uint32_t dropped = 0;
    core::Nanoseconds first = 0, firstSlot = 0;
    for (int picture = 0; picture < 600; ++picture) {
      if (picture == 1) chain.movesClock = true;
      const FrameTiming timing = presenter.beginFrame();
      dropped += timing.dropped;
      if (picture == 0) firstSlot = timing.display;
      if (picture == 1) first = clock.now();
      if (picture >= 1) {
        const core::Nanoseconds afterFlip = (clock.now() - 1'000'000 - 500'000) % 16'666'667;   // the grid's period, which the fake chain flips on
        const core::Nanoseconds afterSlot = (clock.now() - firstSlot) % period;
        if (early) CHECK(afterFlip <= 1 || afterFlip >= 16'666'666);
        else CHECK(afterSlot == 0);   // the clock's own slot, a phase of its own
      }
      clock.set(clock.now() + 2'000'000);   // the frame's work
      presenter.endFrame();
    }
    CHECK(dropped == 0);
    CHECK(clock.now() - first > 597 * period && clock.now() - first < 600 * period + 20'000'000);   // 60 a second
  }
}

// The first slot of the own clock: now with the early start (the picture is due at once, the slots that follow lead the flips), a period from now without it (as before the early start).
void theFirstSlotIsNowWithTheEarlyStart() {
  for (const bool early : {true, false}) {
    FakeClock clock;
    FakeSwapchain chain(clock, 16'666'667);
    chain.movesClock = false;
    SwapchainPresenterConfig config;
    config.pacing = fixedPacing(1);
    config.source = TimingSource::Synthetic;
    config.earlyStart = early;
    clock.set(5'000'000);
    SwapchainPresenter presenter(chain, clock, config);
    const FrameTiming timing = presenter.beginFrame();
    CHECK(timing.display == (early ? 5'000'000 : 5'000'000 + config.pacing.framePeriod));
  }
}

// The compositor's period is believed only while the pictures bear it out. A session that reports 90 Hz (11.1 ms) while the pictures are shown every 16.67 ms would run the simulation at two thirds of
// its speed; after two seconds of pictures that disagree the presenter switches to the refresh fallback, tells the loop once with the first picture after it (the periods in the event, the pacer restarted
// at a tick, no drop), and goes on at 60 a second on the program's own clock, not presented in sync.
void aCompositorThatReportsTheWrongPeriodIsNotBelieved() {
  FakeClock clock;
  FakeSwapchain chain(clock, 11'111'100);
  chain.realPeriod = 16'666'667;
  SwapchainPresenterConfig config = displayConfig(11'111'100);
  config.refreshFallback = aFallback();
  SwapchainPresenter presenter(chain, clock, config);
  std::uint64_t picture = 0;
  FrameTiming timing;
  for (; picture < 400; ++picture) {
    timing = presenter.beginFrame();
    if (timing.event.kind != PacingEventKind::None) break;
    clock.set(clock.now() + 2'000'000);
    presenter.endFrame();
  }
  CHECK(timing.event.kind == PacingEventKind::RefreshRejected && timing.event.reported == 11'111'100);
  CHECK(timing.event.measured >= 16'666'000 && timing.event.measured <= 16'667'500);
  CHECK(presenter.rejectedPeriod() == 11'111'100 && presenter.measuredPeriod() == timing.event.measured);
  CHECK(picture >= 2 * 60 + 1 && picture <= 2 * 60 + 6);   // two windows of sixty intervals, the first picture's lack of one, and the picture the event comes with
  CHECK(timing.ticks == 1 && timing.dropped == 0 && presenter.syntheticPictures() == 1);   // the pacer restarted at a tick; this picture is the first on the own clock
  presenter.endFrame();
  CHECK(chain.modes.back() == rhi::PresentMode::NoSync);
  const RunTotals after = runFor(presenter, clock, 2 * kSecond);
  CHECK(after.events.empty() && presenter.syntheticPictures() == 1 + after.pictures);   // on the own clock for good, and said once
}

// A fallback with the host's expected rate (the display mode's, render-present.md 5b, owner 2026-12-09: a 240 Hz mode in full screen, DWM reporting 4'961'600 ns): taken instead of the 60 when the rejected
// window's measured interval is the expected period's. Here the pictures really come every 4'166'667 ns: the pacing after the reject is the alternative's (four pictures to a tick, 240 a second, 60 ticks), the
// event says so. With a measurement that agrees with neither (16.67 ms against an expected 4.17), the 60 fallback as before, and the event says that.
void aRejectedCompositorFallsBackToTheExpectedRateWhenThePicturesShowIt() {
  const core::Nanoseconds mode = 4'166'667;
  using Shown = std::pair<core::Nanoseconds, core::Nanoseconds>;
  // (reported, real): DWM's drifted report over the mode's flips; over a 60 Hz panel's; and a report far from a measure of about 5 ms, which is not the mode's either (only within 2 % is taken).
  for (const Shown shown : {Shown{4'961'600, mode}, Shown{4'961'600, 16'666'667}, Shown{8'333'333, 5'000'000}}) {
    const core::Nanoseconds reported = shown.first, real = shown.second;
    FakeClock clock;
    FakeSwapchain chain(clock, reported);
    chain.realPeriod = real;
    SwapchainPresenterConfig config = displayConfig(reported);
    config.refreshFallback = aFallback();
    const auto expected = choosePacing({mode, false, 0});
    CHECK(expected.ok());
    config.refreshFallback->ifMeasured = RefreshFallback::ExpectedRate{mode, expected.value};
    SwapchainPresenter presenter(chain, clock, config);
    FrameTiming timing;
    for (std::uint64_t picture = 0; picture < 800; ++picture) {
      timing = presenter.beginFrame();
      if (timing.event.kind != PacingEventKind::None) break;
      clock.set(clock.now() + 1'000'000);
      presenter.endFrame();
    }
    CHECK(timing.event.kind == PacingEventKind::RefreshRejected && timing.event.reported == reported && presenter.rejectedPeriod() == reported);
    presenter.endFrame();
    CHECK(chain.modes.back() == rhi::PresentMode::NoSync);
    if (real == mode) {
      CHECK(timing.event.tookExpectedRate && timing.event.fallbackPeriod == mode && timing.event.measured >= mode - 1000 && timing.event.measured <= mode + 1000);
      CHECK(presenter.picturesPerTick() == 4);
      const RunTotals after = runFor(presenter, clock, 2 * kSecond, 1'000'000);
      CHECK(after.events.empty() && after.pictures >= 470 && after.pictures <= 490 && after.ticks >= 118 && after.ticks <= 122);   // about 240 pictures a second, 60 ticks
    } else {
      CHECK(!timing.event.tookExpectedRate && timing.event.fallbackPeriod == 16'666'667 && presenter.picturesPerTick() == 1);
      const RunTotals after = runFor(presenter, clock, 2 * kSecond);
      CHECK(after.events.empty() && after.pictures >= 118 && after.pictures <= 122);
    }
  }
}

// A compositor that is right is never doubted over a thousand pictures; a timed-out wait or an occluded present is no sample (a presenter that counted them would reject the period below: every second
// picture has a wait that timed out, or is occluded, over a display whose reported period is wrong); heavy frames (12 ms against 11.1) give none either.
void aRightCompositorIsNotDoubtedAndBadPicturesAreNoSample() {
  {
    FakeClock clock;
    FakeSwapchain chain(clock, 16'666'667);
    SwapchainPresenterConfig config = displayConfig(16'666'667);
    config.refreshFallback = aFallback();
    SwapchainPresenter presenter(chain, clock, config);
    const RunTotals run = runFor(presenter, clock, 17 * kSecond);
    CHECK(run.pictures > 1000 && run.events.empty() && presenter.syntheticPictures() == 0 && presenter.rejectedPeriod() == 0);
  }
  for (int what = 0; what < 4; ++what) {   // 0: a control that rejects; 1: waits that time out; 2: occluded presents; 3: heavy frames
    FakeClock clock;
    FakeSwapchain chain(clock, 11'111'100);
    chain.realPeriod = 16'666'667;
    SwapchainPresenterConfig config = displayConfig(11'111'100);
    config.refreshFallback = aFallback();
    SwapchainPresenter presenter(chain, clock, config);
    const RunTotals run = runFor(presenter, clock, 8 * kSecond, what == 3 ? 12'000'000 : 2'000'000, [&](std::uint64_t picture) {
      chain.timeoutNext = what == 1 && picture % 2 == 1;
      chain.occludedNext = what == 2 && picture % 2 == 1;
    });
    if (what == 0) CHECK(!run.events.empty() && presenter.rejectedPeriod() != 0);
    else CHECK(run.events.empty() && presenter.rejectedPeriod() == 0);
    if (what == 1) CHECK(presenter.latencyTimeouts() > 100);
    if (what == 2) CHECK(presenter.occludedPresents() > 100);
  }
}

// A right display over a GPU that is the limit (144 Hz reported, each picture waits two real periods, cheap on the CPU) is not a lie and not doubted: the monitor's whole-multiple windows decide
// nothing, and the fifth in a row is told once.
void aGpuBoundRunOnARightDisplayIsBelievedAndSaidOnce() {
  FakeClock clock;
  FakeSwapchain chain(clock, 6'944'444);
  chain.realPeriod = 13'888'888;
  SwapchainPresenterConfig config = displayConfig(6'944'444);
  config.refreshFallback = aFallback();
  SwapchainPresenter presenter(chain, clock, config);
  const RunTotals run = runFor(presenter, clock, 10 * kSecond, 2'000'000);
  CHECK(presenter.syntheticPictures() == 0 && presenter.rejectedPeriod() == 0);
  CHECK(run.events.size() == 1 && run.events[0] == PacingEventKind::MultipleBelieved);
}

// The rate ladder (render-present.md 5g) as the host makes it for a 240 Hz display: 120 and 60 on the display's own periods, own timeline, NoSync, with the early start, catch-up.
SwapchainPresenterConfig aLadderConfig(core::Nanoseconds period = 4'166'667) {
  SwapchainPresenterConfig config = displayConfig(period);
  config.refreshFallback = aFallback();
  RateLadder ladder;
  for (std::uint32_t pictures = config.pacing.framesPerTick - 1; pictures >= 1; --pictures) {
    if (config.pacing.framesPerTick % pictures != 0) continue;
    Pacing level = fixedPacing(pictures);
    level.framePeriod = period * (config.pacing.framesPerTick / pictures);
    level.catchUp = true;
    ladder.lower.push_back(level);
  }
  config.rateLadder = ladder;
  return config;
}

// A run in which each picture's cost is told, as the host's log does a few pictures late: `cost` before every picture. The events (kind, periods) and the ticks a second at the end.
struct LadderRun {
  std::vector<PacingEvent> events;
  std::uint64_t pictures = 0, ticks = 0;
  float alphaBeforeEvent = -1.0f, alphaAtEvent = -1.0f;
  std::uint32_t ticksAtEvent = 0;
};
LadderRun runWithCost(SwapchainPresenter& presenter, FakeClock& clock, core::Nanoseconds duration, core::Nanoseconds work, core::Nanoseconds cost) {
  LadderRun run;
  const core::Nanoseconds start = clock.now();
  float lastAlpha = -1.0f;
  while (clock.now() - start < duration) {
    if (cost > 0) presenter.noteGpuCost(cost);
    const FrameTiming timing = presenter.beginFrame();
    ++run.pictures;
    run.ticks += timing.ticks;
    if (timing.event.kind != PacingEventKind::None) {
      run.events.push_back(timing.event);
      if (run.events.size() == 1) {
        run.alphaBeforeEvent = lastAlpha;
        run.alphaAtEvent = timing.alpha;
        run.ticksAtEvent = timing.ticks;
      }
    }
    lastAlpha = timing.alpha;
    clock.set(clock.now() + work);
    presenter.endFrame();
  }
  return run;
}

// The owner's bug (2026-12-01): RT at 4K on a 240 Hz panel, the pictures done every 6.1 ms (the GPU's 5.9 ms and 0.3 ms of CPU), 164 a second against 240, no whole multiple of the 4.17 ms period. With the
// cost of the pictures told the refresh check does not reject the compositor (the machine explains the intervals), and the presenter steps down to 120 a second at the start of a tick, once, said once
// with the periods; on the own timeline at 120 the game runs 60 ticks a second (the run's last three seconds), the pictures presented without waiting for the flip.
void aGpuBoundDisplayStepsDownToAnEvenRateAtATick() {
  FakeClock clock;
  FakeSwapchain chain(clock, 4'166'667);
  chain.fixedWait = 5'800'000;
  SwapchainPresenter presenter(chain, clock, aLadderConfig());
  const LadderRun first = runWithCost(presenter, clock, 5 * kSecond, 300'000, 5'900'000);
  CHECK(presenter.rejectedPeriod() == 0 && presenter.syntheticPictures() > 0);
  CHECK(first.events.size() == 1 && first.events[0].kind == PacingEventKind::SteppedDown && first.events[0].reported == 4'166'667 && first.events[0].measured == 2 * 4'166'667);
  CHECK(presenter.picturesPerTick() == 2 && chain.modes.back() == rhi::PresentMode::NoSync);
  CHECK(first.alphaBeforeEvent == 0.75f && first.alphaAtEvent == 0.0f && first.ticksAtEvent == 1);   // the last picture of a tick of four, then a tick's own picture of two
  const LadderRun later = runWithCost(presenter, clock, 3 * kSecond, 300'000, 5'900'000);
  CHECK(later.events.empty() && later.ticks >= 179 && later.ticks <= 181 && later.pictures >= 359 && later.pictures <= 361);   // 120 a second, 60 ticks a second
}

// The same run without the pictures' cost (a device that cannot time its pictures): the continuous intervals are no whole multiple, nothing explains them, and the compositor's period is rejected as it
// was: the cost is what decides. A display-timed run with no ladder, or an own-clock one, never steps.
void withoutTheCostTheSameRunIsRejectedAndOnlyAHandedLadderSteps() {
  {
    FakeClock clock;
    FakeSwapchain chain(clock, 4'166'667);
    chain.fixedWait = 5'800'000;
    SwapchainPresenter presenter(chain, clock, aLadderConfig());
    const LadderRun run = runWithCost(presenter, clock, 6 * kSecond, 300'000, 0);
    CHECK(presenter.rejectedPeriod() == 4'166'667 && run.events.size() >= 1 && run.events[0].kind == PacingEventKind::RefreshRejected);
    for (const PacingEvent& event : run.events) CHECK(event.kind != PacingEventKind::SteppedDown);
    CHECK(presenter.picturesPerTick() == 1);   // the refresh fallback's 60, and the ladder is off for good
    const LadderRun after = runWithCost(presenter, clock, 20 * kSecond, 300'000, 5'900'000);
    CHECK(after.events.empty());
  }
  FakeClock clock;
  FakeSwapchain chain(clock, 4'166'667);
  chain.fixedWait = 5'800'000;
  SwapchainPresenterConfig bare = aLadderConfig();
  bare.rateLadder.reset();
  SwapchainPresenter plain(chain, clock, bare);
  const LadderRun noLadder = runWithCost(plain, clock, 8 * kSecond, 300'000, 5'900'000);   // no ladder: the cost excuses nothing, the old rejection keeps the game at 60
  CHECK(!noLadder.events.empty() && noLadder.events[0].kind == PacingEventKind::RefreshRejected && plain.rejectedPeriod() != 0);
  for (const PacingEvent& event : noLadder.events) CHECK(event.kind != PacingEventKind::SteppedDown);
  FakeClock ownClock;
  FakeSwapchain ownChain(ownClock, 4'166'667);
  SwapchainPresenterConfig own = aLadderConfig();
  own.source = TimingSource::Synthetic;
  own.mode = rhi::PresentMode::NoSync;
  own.refreshFallback.reset();
  SwapchainPresenter onTheClock(ownChain, ownClock, own);
  CHECK(runWithCost(onTheClock, ownClock, 8 * kSecond, 8'000'000, 7'900'000).events.empty() && onTheClock.picturesPerTick() == 4);
}

// A display that holds its rate is left alone: a day course's pictures every 4.17 ms with 1.7 ms of GPU for half a minute give no event, 60 ticks a second, still on the display's timing and in sync.
void aDisplayThatHoldsItsRateIsNeverStepped() {
  FakeClock clock;
  FakeSwapchain chain(clock, 4'166'667);
  SwapchainPresenter presenter(chain, clock, aLadderConfig());
  const LadderRun run = runWithCost(presenter, clock, 30 * kSecond, 600'000, 1'700'000);
  CHECK(run.events.empty() && presenter.picturesPerTick() == 4 && presenter.syntheticPictures() == 0 && chain.modes.back() == rhi::PresentMode::Sync);
  CHECK(run.ticks >= 1799 && run.ticks <= 1801);
}

// The way back up: once the GPU has room (1.5 ms against the 4.17 ms of 240 Hz) for five seconds the presenter returns to the display's timing and sync, again at the start of a tick, said once, and a
// refresh check afresh; the game is 60 ticks a second on both sides of it. (The first run is the owner's night course, the second the light stretch after it.)
void theGpuHavingRoomStepsBackUpToTheDisplaysRate() {
  FakeClock clock;
  FakeSwapchain chain(clock, 4'166'667);
  chain.fixedWait = 5'800'000;
  SwapchainPresenter presenter(chain, clock, aLadderConfig());
  runWithCost(presenter, clock, 5 * kSecond, 300'000, 5'900'000);
  CHECK(presenter.picturesPerTick() == 2);
  chain.fixedWait = 0;   // the light stretch: the wait is the display's own flip again
  const LadderRun light = runWithCost(presenter, clock, 10 * kSecond, 600'000, 1'500'000);
  CHECK(light.events.size() == 1 && light.events[0].kind == PacingEventKind::SteppedUp && light.events[0].reported == 2 * 4'166'667 && light.events[0].measured == 4'166'667);
  CHECK(presenter.picturesPerTick() == 4 && chain.modes.back() == rhi::PresentMode::Sync && presenter.rejectedPeriod() == 0);
  CHECK(light.alphaBeforeEvent == 0.5f && light.alphaAtEvent == 0.0f && light.ticksAtEvent == 1);   // the last picture of a tick of two, then a tick's own picture of four
  const LadderRun held = runWithCost(presenter, clock, 3 * kSecond, 600'000, 1'500'000);
  CHECK(held.events.empty() && held.ticks >= 179 && held.ticks <= 181);
}

// The Mac's ladder (`RatePolicy::mac`, render-present.md 5g "the Mac's policy") on its 120 Hz display. A heavy shot (pictures 10.3 ms apart, 9.8 ms of cost) steps down after three windows; at 60 the
// costs are the lower clock's (9.1 ms: the old rule never finds room); the presenter probes 120 again (said as ProbedUp), keeps it, and is back on the display's timing and sync. A display change in
// between (`rearm` with the same configuration) keeps the policy. Each picture's `picturePeriod` is the level's. The same run with the PC's policy stays at 60. Ten minutes of the heavy shot probe and
// fall back again and again, and the compositor is never rejected for it.
void theMacsLadderProbesItsWayBackUp() {
  const auto macConfig = [](bool probing) {
    SwapchainPresenterConfig config = aLadderConfig(8'333'333);
    config.rateLadder->policy = probing ? RatePolicy::mac() : RatePolicy{};
    return config;
  };
  struct Phase {
    std::vector<PacingEventKind> events;
    core::Nanoseconds lastPeriod = 0;
  };
  const auto phase = [](SwapchainPresenter& presenter, FakeClock& clock, FakeSwapchain& chain, core::Nanoseconds duration, bool heavy) {
    Phase out;
    chain.fixedWait = heavy ? 10'000'000 : 0;
    const core::Nanoseconds start = clock.now();
    while (clock.now() - start < duration) {
      const bool top = presenter.picturesPerTick() == 2;
      presenter.noteGpuCost(heavy ? (top ? 9'800'000 : 12'000'000) : (top ? 6'600'000 : 9'100'000));
      const FrameTiming timing = presenter.beginFrame();
      if (timing.event.kind != PacingEventKind::None) out.events.push_back(timing.event.kind);
      out.lastPeriod = timing.picturePeriod;
      clock.set(clock.now() + 300'000);
      presenter.endFrame();
    }
    return out;
  };
  for (const bool probing : {true, false}) {
    FakeClock clock;
    FakeSwapchain chain(clock, 8'333'333);
    const SwapchainPresenterConfig config = macConfig(probing);
    SwapchainPresenter presenter(chain, clock, config);
    const Phase light = phase(presenter, clock, chain, 10 * kSecond, false);
    CHECK(light.events.empty() && light.lastPeriod == 8'333'333);
    presenter.rearm(config);   // a display change: the policy is the configuration's, not lost
    const Phase shot = phase(presenter, clock, chain, 4 * kSecond, true);
    CHECK(shot.events.size() == 1 && shot.events[0] == PacingEventKind::SteppedDown && presenter.picturesPerTick() == 1 && shot.lastPeriod == 2 * 8'333'333);
    const Phase after = phase(presenter, clock, chain, 10 * kSecond, false);
    if (probing) {
      CHECK(after.events.size() == 1 && after.events[0] == PacingEventKind::ProbedUp);
      CHECK(presenter.picturesPerTick() == 2 && after.lastPeriod == 8'333'333 && chain.modes.back() == rhi::PresentMode::Sync && presenter.rejectedPeriod() == 0);
    } else {
      CHECK(after.events.empty() && presenter.picturesPerTick() == 1);   // the PC's rule: the costs at 60 have no room
    }
  }
  FakeClock clock;
  FakeSwapchain chain(clock, 8'333'333);
  SwapchainPresenter presenter(chain, clock, macConfig(true));
  const Phase overload = phase(presenter, clock, chain, 600 * kSecond, true);
  std::size_t probes = 0, downs = 0;
  for (const PacingEventKind kind : overload.events) {
    CHECK(kind == PacingEventKind::ProbedUp || kind == PacingEventKind::SteppedDown);
    probes += kind == PacingEventKind::ProbedUp;
    downs += kind == PacingEventKind::SteppedDown;
  }
  CHECK(probes >= 8 && probes <= 12 && downs == probes + 1 && presenter.picturesPerTick() == 1 && presenter.rejectedPeriod() == 0);
}

// A compositor that lies is still rejected with the ladder set, and the ladder then stays off for good (the refresh fallback's 60 own clock, one picture to a tick, has nothing below): a 240 Hz
// report over a 90 Hz panel with cheap pictures.
void aRefreshRejectionTurnsTheLadderOffForGood() {
  FakeClock clock;
  FakeSwapchain chain(clock, 4'166'667);
  chain.realPeriod = 11'111'111;
  SwapchainPresenter presenter(chain, clock, aLadderConfig());
  const LadderRun run = runWithCost(presenter, clock, 30 * kSecond, 600'000, 600'000);
  CHECK(presenter.rejectedPeriod() == 4'166'667 && presenter.picturesPerTick() == 1);
  CHECK(!run.events.empty() && run.events[0].kind == PacingEventKind::RefreshRejected);
  for (const PacingEvent& event : run.events) CHECK(event.kind != PacingEventKind::SteppedDown && event.kind != PacingEventKind::SteppedUp);
}

// A GPU-bound run where no ladder can act (144 Hz: Accumulated pacing, nothing below) is still rejected, whatever cost is told: the cost excuses the intervals only where a step down can follow, because the
// rejection is what keeps the game at 60 ticks a second on the own clock there (review, 2026-12-01).
void aGpuBoundRunWithNoLadderIsStillRejected() {
  FakeClock clock;
  FakeSwapchain chain(clock, 6'944'444);
  chain.fixedWait = 9'700'000;
  SwapchainPresenterConfig config = displayConfig(6'944'444);
  config.refreshFallback = aFallback();
  SwapchainPresenter presenter(chain, clock, config);
  const LadderRun run = runWithCost(presenter, clock, 6 * kSecond, 300'000, 9'800'000);
  CHECK(presenter.rejectedPeriod() == 6'944'444 && !run.events.empty() && run.events[0].kind == PacingEventKind::RefreshRejected);
  const LadderRun after = runWithCost(presenter, clock, 3 * kSecond, 300'000, 9'800'000);
  CHECK(after.ticks >= 178 && after.ticks <= 182);   // 60 a second on the own clock
}

// A machine slower than 60 pictures a second at the top of 240 Hz (55 a second, 18 ms a picture) is slow, not stalled: the level-independent stall floor lets the window count, and it steps down.
void aMachineBelowSixtyPicturesASecondStillStepsDown() {
  FakeClock clock;
  FakeSwapchain chain(clock, 4'166'667);
  chain.fixedWait = 17'800'000;
  SwapchainPresenter presenter(chain, clock, aLadderConfig());
  const LadderRun run = runWithCost(presenter, clock, 8 * kSecond, 400'000, 18'000'000);
  CHECK(!run.events.empty() && run.events[0].kind == PacingEventKind::SteppedDown && presenter.rejectedPeriod() == 0);
}

// The flap memory survives the climb back to the top: down, up, down at once, and the second wait for the way up is twice the first (10 windows against 5), through the presenter.
void theWaitForTheWayUpDoublesAcrossTheTop() {
  FakeClock clock;
  FakeSwapchain chain(clock, 4'166'667);
  SwapchainPresenter presenter(chain, clock, aLadderConfig());
  const auto stage = [&](std::uint32_t want, core::Nanoseconds wait, core::Nanoseconds cost) {   // seconds until the presenter is at `want`, -1 after 40
    chain.fixedWait = wait;
    const core::Nanoseconds begin = clock.now();
    while (presenter.picturesPerTick() != want && clock.now() - begin < 40 * kSecond) runWithCost(presenter, clock, 100'000'000, 300'000, cost);
    return presenter.picturesPerTick() == want ? static_cast<double>(clock.now() - begin) / 1e9 : -1.0;
  };
  CHECK(stage(2, 5'800'000, 5'900'000) > 0);
  const double first = stage(4, 0, 1'500'000);
  CHECK(stage(2, 5'800'000, 5'900'000) > 0);
  const double second = stage(4, 0, 1'500'000);
  CHECK(first > 4.5 && first < 8.0 && second > 9.5 && second < 14.0);
}

// A window that is not shown has no flips to miss: pictures held back by an occluded stretch are not a missing window, however busy the costs.
void anOccludedStretchIsNoMissingWindow() {
  FakeClock clock;
  FakeSwapchain chain(clock, 4'166'667);
  SwapchainPresenter presenter(chain, clock, aLadderConfig());
  for (int round = 0; round < 8; ++round) {
    chain.occludedNext = true;
    runWithCost(presenter, clock, 900'000'000, 400'000, 5'900'000);
    chain.occludedNext = false;
    runWithCost(presenter, clock, 300'000'000, 300'000, 5'900'000);
  }
  CHECK(presenter.picturesPerTick() == 4);
}

// The `--vrr` cap (`Pacing::minPicturePeriod`, host::kVrrCapPercent): no two pictures start closer than the cap on a machine that could draw faster (1 ms pictures, 4.3 ms cap), the starts are exactly a
// cap apart (a grid of the clock: jitter of a sleep does not add up), a stall is not caught up by a burst (the picture after it starts at once and the next a cap later), and a machine slower than the cap is
// never slept (the clock's sleeps stop with the cap not met).
void aCappedUncappedTimelineSpacesThePicturesAndNeverBursts() {
  constexpr core::Nanoseconds cap = 4'295'567;
  FakeClock clock;
  FakeSwapchain chain(clock, 4'166'667);
  chain.movesClock = false;
  SwapchainPresenterConfig config;
  config.pacing = uncappedPacing(cap, 4'166'667);
  config.source = TimingSource::Synthetic;
  config.mode = rhi::PresentMode::Tearing;
  SwapchainPresenter presenter(chain, clock, config);
  clock.set(5'000'000);
  std::vector<core::Nanoseconds> starts;
  for (int picture = 0; picture < 600; ++picture) {
    const FrameTiming timing = presenter.beginFrame();
    starts.push_back(timing.display);
    CHECK(timing.dropped == 0 && timing.ticks <= 1);
    clock.set(clock.now() + (picture == 300 ? 30'000'000 : 1'000'000));   // one stall of 30 ms
    presenter.endFrame();
  }
  for (std::size_t k = 1; k < starts.size(); ++k) {
    CHECK(starts[k] - starts[k - 1] >= cap);
    if (k != 301 && k != 302) CHECK(starts[k] - starts[k - 1] == cap);   // the picture after the stall starts at once, the one after it a cap later
  }
  CHECK(starts[301] - starts[300] >= 30'000'000 && starts[302] - starts[301] == cap);
  CHECK(chain.modes.back() == rhi::PresentMode::Tearing);
  // A machine slower than the cap: 9 ms pictures, no sleeps from the cap.
  presenter.beginFrame();   // (the first is still held to the cap by the last fast picture)
  clock.set(clock.now() + 9'000'000);
  presenter.endFrame();
  const int sleeps = clock.sleeps;
  for (int picture = 0; picture < 50; ++picture) {
    presenter.beginFrame();
    clock.set(clock.now() + 9'000'000);
    presenter.endFrame();
  }
  CHECK(clock.sleeps == sleeps);
  // A sleep that wakes late every other time (0.4 ms): the grid does not drift (the average gap stays the cap) and no gap is under the floor, the panel's own period, which a pair of pictures after a long
  // sleep and a short one would otherwise be (the owner's panel: starts 3.8 ms apart against a 4.17 ms panel, measured with the grid alone).
  {
    FakeClock late;
    late.overshoot = 400'000;
    FakeSwapchain lateChain(late, 4'166'667);
    lateChain.movesClock = false;
    SwapchainPresenterConfig lateConfig = config;
    SwapchainPresenter jittery(lateChain, late, lateConfig);
    late.set(5'000'000);
    core::Nanoseconds first = 0, last = 0, tightest = 1'000'000'000;
    constexpr int pictures = 2000;
    for (int picture = 0; picture < pictures; ++picture) {
      const core::Nanoseconds start = jittery.beginFrame().display;
      if (picture == 0) first = start;
      else tightest = std::min(tightest, start - last);
      last = start;
      late.set(late.now() + 1'000'000);
      jittery.endFrame();
    }
    CHECK(tightest >= 4'166'667);
    const core::Nanoseconds average = (last - first) / (pictures - 1);   // (the floor counts from the real start, so the overshoot of every other sleep slows the average a little: 1.7 % here)
    CHECK(average >= cap - cap / 100 && average <= cap + cap * 3 / 100);
  }
  // Uncapped with no cap (`--rate uncapped`): never slept for a shown window, as before.
  FakeClock free;
  FakeSwapchain freeChain(free, 4'166'667);
  freeChain.movesClock = false;
  SwapchainPresenterConfig open;
  open.pacing = uncappedPacing();
  open.source = TimingSource::Synthetic;
  SwapchainPresenter uncapped(freeChain, free, open);
  for (int picture = 0; picture < 20; ++picture) {
    uncapped.beginFrame();
    free.set(free.now() + 500'000);
    uncapped.endFrame();
  }
  CHECK(free.sleeps == 0);
}

// After a pause the cap's grid starts afresh: the first picture after `resume` starts at once, not a cap after a start from before the pause (a minute earlier).
void theCapRestartsAfterAPause() {
  constexpr core::Nanoseconds cap = 4'295'567;
  FakeClock clock;
  FakeSwapchain chain(clock, 4'166'667);
  chain.movesClock = false;
  SwapchainPresenterConfig config;
  config.pacing = uncappedPacing(cap);
  config.source = TimingSource::Synthetic;
  SwapchainPresenter presenter(chain, clock, config);
  clock.set(5'000'000);
  for (int picture = 0; picture < 5; ++picture) {
    presenter.beginFrame();
    presenter.endFrame();
  }
  clock.set(clock.now() + 60 * kSecond);
  presenter.resume();
  const core::Nanoseconds before = clock.now();
  const int sleeps = clock.sleeps;
  const FrameTiming timing = presenter.beginFrame();
  CHECK(timing.display == before && clock.sleeps == sleeps);
}

// After a switch `changePacing` retunes the fallback's own-clock pacing: the source stays the own timeline and the present mode the fallback's (a display pacing is never put on the own timeline, and
// the config is not changed under the presenter): 120 pictures a second after it, still NoSync, all timed on the timeline.
void changePacingAfterASwitchKeepsTheFallbacksSourceAndMode() {
  FakeClock clock;
  FakeSwapchain chain(clock, 11'111'100);
  chain.realPeriod = 16'666'667;
  SwapchainPresenterConfig config = displayConfig(11'111'100);
  config.refreshFallback = aFallback();
  SwapchainPresenter presenter(chain, clock, config);
  runFor(presenter, clock, 3 * kSecond);
  CHECK(presenter.rejectedPeriod() != 0);
  const std::uint64_t timed = presenter.syntheticPictures();
  const std::size_t modes = chain.modes.size();
  presenter.changePacing(fixedPacing(2));
  chain.movesClock = false;   // 120 pictures a second are faster than this fake display's flips: the pictures are timed on the timeline alone
  const FrameTiming first = presenter.beginFrame();
  presenter.endFrame();
  const FrameTiming second = presenter.beginFrame();
  presenter.endFrame();
  CHECK(first.ticks == 1 && second.ticks == 0 && second.display - first.display == fixedPacing(2).framePeriod);   // the pattern of two pictures to a tick on the timeline
  CHECK(presenter.syntheticPictures() == timed + 2 && chain.modes.size() == modes + 2 && chain.modes.back() == rhi::PresentMode::NoSync);
}

// A display change (render-present.md 5a, D2001, K10 B6): the window moves from a display whose compositor lied (so the presenter fell back to the own clock for good) to one that is right. `rearm` puts
// the presenter back on the display's timing, in sync, with the refresh check afresh and the rejected period forgotten; on a display that lies again the check rejects it again; the picture count goes on.
void aNewDisplayRearmsTheRefreshCheck() {
  FakeClock clock;
  FakeSwapchain chain(clock, 11'111'100);
  chain.realPeriod = 16'666'667;
  SwapchainPresenterConfig config = displayConfig(11'111'100);
  config.refreshFallback = aFallback();
  SwapchainPresenter presenter(chain, clock, config);
  runFor(presenter, clock, 3 * kSecond);
  CHECK(presenter.rejectedPeriod() == 11'111'100 && presenter.syntheticPictures() > 0);   // the fallback is in force
  const std::uint64_t pictures = presenter.pictures(), synthetic = presenter.syntheticPictures();
  chain.moveToDisplay(16'666'667);   // a right 60 Hz display
  SwapchainPresenterConfig right = displayConfig(16'666'667);
  right.refreshFallback = aFallback();
  presenter.rearm(right);
  CHECK(presenter.rejectedPeriod() == 0 && presenter.measuredPeriod() == 0 && presenter.pictures() == pictures);
  const std::size_t modes = chain.modes.size();
  const RunTotals run = runFor(presenter, clock, 17 * kSecond);   // longer than the check needs to decide: a right display is not doubted again
  CHECK(run.events.empty() && presenter.rejectedPeriod() == 0 && presenter.syntheticPictures() == synthetic);   // no picture on the own timeline any more
  CHECK(chain.modes.size() > modes && chain.modes.back() == rhi::PresentMode::Sync);
  CHECK(run.ticks > 16 * 60 && run.ticks < 18 * 60);   // 60 ticks a second on the new display

  chain.moveToDisplay(11'111'100, 16'666'667);   // a third display that lies as the first did
  presenter.rearm(config);
  const RunTotals again = runFor(presenter, clock, 3 * kSecond);
  CHECK(!again.events.empty() && again.events[0] == PacingEventKind::RefreshRejected && presenter.rejectedPeriod() == 11'111'100);   // the check is armed again and decides again
}

// A rearm in the middle of a tick, onto a display of the same pictures to a tick, loses no picture: 120 ticks at 4 to a tick are 480 pictures with the rearm at any of them (the windowed run's count,
// `host_live_smoke`; a rearm that started a tick afresh cut the tick it fell in short and drew 479). Onto another count of pictures to a tick the next picture starts a tick.
void aRearmInATickKeepsThePicturesOwed() {
  for (std::uint32_t at = 1; at < 8; ++at) {
    FakeClock clock;
    FakeSwapchain chain(clock, 4'166'667);
    SwapchainPresenter presenter(chain, clock, displayConfig(4'166'667));
    std::uint32_t ticks = 0, pictures = 0;
    while (ticks < 120 || pictures % 4 != 0) {   // the loop's end: the ticks done and the last one's pictures drawn
      const FrameTiming timing = presenter.beginFrame();
      ticks += timing.ticks;
      if (ticks > 120) break;
      presenter.endFrame();
      ++pictures;
      if (pictures == at) presenter.rearm(displayConfig(4'166'667));
    }
    CHECK(ticks == 120 && pictures == 480);
  }
  FakeClock clock;
  FakeSwapchain chain(clock, 4'166'667);
  SwapchainPresenter presenter(chain, clock, displayConfig(4'166'667));
  for (int i = 0; i < 3; ++i) {
    presenter.beginFrame();
    presenter.endFrame();
  }
  chain.moveToDisplay(8'333'333);
  presenter.rearm(displayConfig(8'333'333));
  const FrameTiming next = presenter.beginFrame();
  CHECK(next.ticks == 1 && next.alpha == 0.0f && next.frame == 3);   // another pattern: a tick starts
  presenter.endFrame();
}

// A rearm onto a pacing that cannot be paced is the caller's refusal, not the presenter's half-change: it throws as the constructor does and leaves what was in force.
void aRearmWithNoPacingIsRefusedAndChangesNothing() {
  FakeClock clock;
  FakeSwapchain chain(clock, 16'666'667);
  SwapchainPresenter presenter(chain, clock, displayConfig(16'666'667));
  runFor(presenter, clock, kSecond);
  bool threw = false;
  try {
    presenter.rearm(SwapchainPresenterConfig{});
  } catch (const std::invalid_argument&) {
    threw = true;
  }
  CHECK(threw);
  const RunTotals after = runFor(presenter, clock, kSecond);
  CHECK(after.pictures > 50 && presenter.syntheticPictures() == 0);   // still the display's
}

// "Always 60" (owner, 2026-11-25) through the fallback: a display that really shows 45 pictures a second behind a compositor that reports 60 (a session limit). The presenter rejects the period, and over
// the next ten seconds of the fake clock the simulation steps 60 ticks a second, some pictures stepping two. With the same pictures and no catch-up (the default of a pacing) each picture steps one and
// the second holds 45: that pins what the default leaves alone.
void aDisplayBelowSixtyKeepsSixtyTicksThroughTheFallback() {
  for (const bool catchUp : {true, false}) {
    FakeClock clock;
    FakeSwapchain chain(clock, 16'666'667);
    chain.realPeriod = 22'222'222;
    SwapchainPresenterConfig config = displayConfig(16'666'667);
    config.refreshFallback = aFallback(catchUp);
    SwapchainPresenter presenter(chain, clock, config);
    runFor(presenter, clock, 4 * kSecond);
    CHECK(presenter.rejectedPeriod() == 16'666'667 && presenter.measuredPeriod() > 22'000'000 && presenter.measuredPeriod() < 22'500'000);
    const RunTotals run = runFor(presenter, clock, 10 * kSecond);
    if (catchUp) {
      CHECK(run.ticks >= 596 && run.ticks <= 604);                  // 60 ticks to the second
      CHECK(run.pictures >= 446 && run.pictures <= 454);            // on 45 pictures
      CHECK(run.dropped >= 146 && run.dropped <= 154);              // the pictures the display could not show
    } else {
      CHECK(run.ticks == run.pictures && run.pictures >= 446 && run.pictures <= 454);   // 45 ticks to the second
    }
  }
}

// A pause is not lost time: the loop idles (no input focus, a minimised window: no picture is timed) and goes on. With a pacing that catches up, the jump of the timeline across the pause would be five seconds
// of dropped pictures and four ticks owed in the first picture after it; `resume` (the loop calls it on the first picture after an idle stretch) starts the timeline afresh and rebases the pacer, so that
// picture steps one tick and counts no drop. The control without the call shows what it prevents.
void aPauseIsNeitherDroppedPicturesNorOwedTicks() {
  for (const bool resumed : {true, false}) {
    FakeClock clock;
    FakeSwapchain chain(clock, 16'666'667);
    SwapchainPresenterConfig config;
    config.pacing = fixedPacing(1);
    config.pacing.catchUp = true;
    config.source = TimingSource::Synthetic;
    config.mode = rhi::PresentMode::NoSync;
    config.earlyStart = true;
    SwapchainPresenter presenter(chain, clock, config);
    const RunTotals before = runFor(presenter, clock, 2 * kSecond);
    CHECK(before.dropped == 0 && before.ticks == before.pictures);
    clock.set(clock.now() + 5 * kSecond);   // the idle stretch: the loop does not ask the presenter
    if (resumed) presenter.resume();
    const FrameTiming timing = presenter.beginFrame();
    if (resumed) {
      CHECK(timing.ticks == 1 && timing.dropped == 0);
    } else {
      CHECK(timing.dropped > 100 && timing.ticks == kMaxTicksPerPicture);
    }
    presenter.endFrame();
    const RunTotals after = runFor(presenter, clock, kSecond);
    if (resumed) CHECK(after.dropped == 0 && after.ticks == after.pictures);
  }
}

// An own-clock run on a panel slower than the timeline (the Deck's measured 16,715,100 ns under fixedPacing(1)): the display really shows 59.83 pictures a second, so about one slot in 345 has no
// picture, about ten in a minute. The count is the display's (the pictures it could not show), not the clock's phantom: no more than a drop per few seconds, and with catch-up the ticks hold 60 a second.
void aPanelSlowerThanTheTimelineDropsOneSlotInAWhile() {
  for (const bool catchUp : {true, false}) {
    FakeClock clock;
    FakeSwapchain chain(clock, 16'715'100);
    SwapchainPresenterConfig config;
    config.pacing = fixedPacing(1);
    config.pacing.catchUp = catchUp;
    config.source = TimingSource::Synthetic;
    config.mode = rhi::PresentMode::NoSync;
    config.earlyStart = true;
    SwapchainPresenter presenter(chain, clock, config);
    const RunTotals run = runFor(presenter, clock, 60 * kSecond);
    CHECK(run.dropped >= 8 && run.dropped <= 12);
    CHECK(run.pictures >= 3'585 && run.pictures <= 3'595);
    if (catchUp) CHECK(run.ticks >= 3'594 && run.ticks <= 3'602);   // 60 ticks to the second
    else CHECK(run.ticks == run.pictures);
  }
}

}  // namespace

namespace {   // the helpers of the grid tests below (a merged executable: no names shared with the other suites)

constexpr core::Nanoseconds k90Hz = 11'111'111;

// What a run of display-timed pictures stepped, in periods from the last picture's display time (a 0 is a picture with no game time, a 2 one the pacer counts as dropped), and what the
// grid's own rule (the first refresh after the start) would have stepped for the same starts.
struct GridRun {
  std::vector<std::int64_t> steps, gridSteps;
  std::uint64_t ticks = 0, dropped = 0;
  bool onTheGridsRule = true;   // every picture was predicted at the grid's first refresh after its start
};

GridRun runOnGrid(FakeSwapchain& chain, FakeClock& clock, int pictures, std::uint32_t latencyPeriods = 0, core::Nanoseconds period = k90Hz) {
  SwapchainPresenterConfig config = displayConfig(period);
  config.latencyPeriods = latencyPeriods;
  SwapchainPresenter presenter(chain, clock, config);
  GridRun run;
  core::Nanoseconds last = 0, lastGrid = 0;
  for (int picture = 0; picture < pictures; ++picture) {
    const FrameTiming timing = presenter.beginFrame();
    const core::Nanoseconds grid = chain.timing().nextRefreshAfter(clock.now());   // the picture started when the wait returned
    run.onTheGridsRule = run.onTheGridsRule && timing.display == grid + static_cast<core::Nanoseconds>(latencyPeriods) * period;
    if (picture > 0) {
      run.steps.push_back((timing.display - last + period / 2) / period);
      run.gridSteps.push_back((grid - lastGrid + period / 2) / period);
    }
    last = timing.display;
    lastGrid = grid;
    run.ticks += timing.ticks;
    run.dropped += timing.dropped;
    clock.set(clock.now() + 2'000'000);   // the picture's CPU time
    presenter.endFrame();
  }
  return run;
}

std::size_t count(const std::vector<std::int64_t>& steps, std::int64_t value) { return static_cast<std::size_t>(std::count(steps.begin(), steps.end(), value)); }

// A grid that is the display's own (the pictures start 0.5 ms after a refresh, in the middle of a cell): every picture is predicted at the grid's first refresh after its start, exactly
// as before the snap existed, whatever the length of the run. A presenter that timed pictures by its own cadence everywhere would drift off the real flips and fail the equality.
void aRealGridIsTheGridsRule() {
  FakeClock clock;
  FakeSwapchain chain(clock, k90Hz);
  const GridRun run = runOnGrid(chain, clock, 3000);
  CHECK(run.onTheGridsRule && run.dropped == 0);
  CHECK(count(run.steps, 1) == run.steps.size());
  CHECK(run.ticks >= 1999 && run.ticks <= 2001);   // 90 pictures a second give 60 ticks a second

  FakeClock slowClock;   // the same on a real display that is slower than the pictures it was offered: a picture misses a refresh now and then, and the grid sees it
  FakeSwapchain slow(slowClock, k90Hz);
  slow.startJitter = [](int wait) { return wait % 50 == 49 ? k90Hz : 0; };   // every fiftieth wait returns a period late: a picture that missed its flip
  const GridRun missed = runOnGrid(slow, slowClock, 500);
  CHECK(missed.onTheGridsRule && count(missed.steps, 2) == 10 && count(missed.steps, 1) == missed.steps.size() - 10 && missed.dropped == 10);
}

// A synthetic grid (Proton): the pictures start within 0.3 ms either side of one of its edges, as the real flips and a grid made of exact multiples of the period from the clock's zero can
// fall. The grid's own rule steps 0 and 2 about the edge (a picture with no game time, then one that loses a period); the cadence holds every step to 1 and loses no tick.
void aSyntheticGridAtTheStartsEdgeStepsOneAtATime() {
  FakeClock clock;
  FakeSwapchain chain(clock, k90Hz);
  chain.startOffset = 0;
  chain.startJitter = [](int wait) { return static_cast<core::Nanoseconds>((wait * 7919) % 601 - 300) * 1000; };   // +-0.3 ms, the same every run
  const GridRun run = runOnGrid(chain, clock, 3000);
  CHECK(count(run.gridSteps, 0) > 100 && count(run.gridSteps, 2) > 100);   // the hazard is there: the grid's rule alone steps 0 and 2
  CHECK(count(run.steps, 1) == run.steps.size() && run.dropped == 0);
  CHECK(run.ticks >= 1999 && run.ticks <= 2001);
}

// The phase of the real flips drifts across the synthetic grid's cell (the real period is 1.5 us longer than the reported one) while the starts stay about an edge and then leave it: the
// steps are 1, with the one 2 the grid has when a start leaves the edge's neighbourhood for the next cell (a picture the reported period says is lost), never a 0 and never a 0 then a 2.
void aDriftingSyntheticGridLosesNoTickButTheOneItsPeriodDoes() {
  FakeClock clock;
  FakeSwapchain chain(clock, k90Hz);
  chain.realPeriod = k90Hz + 1500;
  chain.realPhase = -3'000'000;   // the starts (0.5 ms after a real refresh) begin 2.5 ms before an edge of the reported grid and drift across it
  chain.startJitter = [](int wait) { return static_cast<core::Nanoseconds>((wait * 7919) % 601 - 300) * 1000; };
  const GridRun run = runOnGrid(chain, clock, 4500);
  CHECK(count(run.steps, 0) == 0);
  CHECK(count(run.steps, 2) == 1 && run.dropped == 1);
  CHECK(count(run.steps, 1) == run.steps.size() - 1);
  CHECK(count(run.gridSteps, 0) > 20);   // the grid's rule alone would have stepped 0 (and then 2) about the edge
}

// The snap in itself: the grid's rule with no earlier picture, in the middle of a cell, and when the grid's period changed; the cadence about an edge, whichever side of it the start is.
void theSnapKeepsTheGridsRuleExceptAboutAnEdge() {
  const core::Nanoseconds period = 12'000'000;
  const RefreshSnapHistory last{true, 120'200'000, 132'000'000, period};   // started 0.2 ms after the edge at 120 ms, predicted at the refresh of 132 ms
  CHECK(snapToRefresh(144'000'000, period, 132'200'000, {}) == 144'000'000);        // no earlier picture: the grid's rule
  CHECK(snapToRefresh(144'000'000, period, 136'000'000, last) == 144'000'000);      // mid-cell (8 ms to the refresh): the grid's rule
  CHECK(snapToRefresh(144'000'000, period, 132'200'000, {true, 120'200'000, 132'000'000, period + 1}) == 144'000'000);   // the grid's period is not the one it was: the grid's rule
  // A period after the last, 0.2 ms before the edge at 132 ms the grid says 132 ms, and the cadence 144 ms (one period on from the last picture's 132 ms): the start's side of the edge does not matter.
  CHECK(snapToRefresh(132'000'000, period, 131'800'000, last) == 144'000'000);
  CHECK(snapToRefresh(144'000'000, period, 132'200'000, last) == 144'000'000);
  // A picture that really came two periods later (a missed flip) steps two, on either side of the edge at 144 ms.
  CHECK(snapToRefresh(144'000'000, period, 143'900'000, last) == 156'000'000);
  CHECK(snapToRefresh(156'000'000, period, 144'100'000, last) == 156'000'000);
}

// The cadence is the last picture's, and wherever the timeline restarts it is forgotten: the picture after a `rearm`, a `resume` or a `changePacing` follows the grid's rule, though the starts
// are about an edge where the cadence would say otherwise for some of them (a stale history after a new display would distort its first pictures).
void theCadenceIsForgottenWhereTheTimelineRestarts() {
  for (int restart = 0; restart < 3; ++restart) {
    FakeClock clock;
    FakeSwapchain chain(clock, k90Hz);
    chain.startOffset = 0;
    chain.startJitter = [](int wait) { return static_cast<core::Nanoseconds>((wait * 7919) % 601 - 300) * 1000; };
    const SwapchainPresenterConfig config = displayConfig(k90Hz);
    SwapchainPresenter presenter(chain, clock, config);
    bool onTheGrid = true;
    for (int picture = 0; picture < 400; ++picture) {
      if (picture > 0 && restart == 0) presenter.rearm(config);
      if (picture > 0 && restart == 1) presenter.resume();
      if (picture > 0 && restart == 2) presenter.changePacing(config.pacing);
      const FrameTiming timing = presenter.beginFrame();
      onTheGrid = onTheGrid && timing.display == chain.timing().nextRefreshAfter(clock.now());
      clock.set(clock.now() + 2'000'000);
      presenter.endFrame();
    }
    CHECK(onTheGrid);
  }
}

// The compositor's latency is added to the snapped refresh, not stored in the cadence: with one period of latency the steps are the same and every prediction is the refresh plus that period.
void theLatencyIsAddedAfterTheSnap() {
  FakeClock clock;
  FakeSwapchain chain(clock, k90Hz);
  chain.startOffset = 0;
  chain.startJitter = [](int wait) { return static_cast<core::Nanoseconds>((wait * 7919) % 601 - 300) * 1000; };
  const GridRun run = runOnGrid(chain, clock, 1000, 1);
  CHECK(count(run.steps, 1) == run.steps.size() && run.dropped == 0);
}

}  // namespace

// The compositor holds a picture for `latencyPeriods` periods after the next refresh: the predicted display time is that much later than the grid's next refresh, the same for every
// picture (so the table of ticks and alphas is unchanged).
void theCompositorsLatencyIsInThePredictedTime() {
  FakeClock clock;
  FakeSwapchain chain(clock, 4'166'667);
  SwapchainPresenterConfig config = displayConfig(4'166'667);
  SwapchainPresenter plain(chain, clock, config);
  const core::Nanoseconds first = plain.beginFrame().display;
  FakeClock clock2;
  FakeSwapchain chain2(clock2, 4'166'667);
  config.latencyPeriods = 2;
  SwapchainPresenter late(chain2, clock2, config);
  const FrameTiming a = late.beginFrame();
  CHECK(a.display - first == 2 * 4'166'667);
  const FrameTiming b = late.beginFrame();
  CHECK(b.display - a.display == 4'166'667 && a.ticks && a.alpha == 0.0f && b.alpha == 0.25f);
}

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runSwapchainPresenterUnit() {
  theCompositorsLatencyIsInThePredictedTime();
  aRealGridIsTheGridsRule();
  aSyntheticGridAtTheStartsEdgeStepsOneAtATime();
  aDriftingSyntheticGridLosesNoTickButTheOneItsPeriodDoes();
  theSnapKeepsTheGridsRuleExceptAboutAnEdge();
  theCadenceIsForgottenWhereTheTimelineRestarts();
  theLatencyIsAddedAfterTheSnap();
  aFixedDisplayGivesTheTable();
  latencyDoesNotHoldPictures();
  anUnevenDisplayAccumulates();
  noDisplayTimingFallsBackToTheClock();
  aRateAskedForRunsOnTheTimelineAndAStallDropsPictures();
  anUnpacedTimelineNeverSleepsAndNeverJumpsAStall();
  anUncappedTimelineIsTheClockAndSleepsOnlyWhenOccluded();
  anOccludedPresentSleepsInsteadOfSpinning();
  anOwnClockPictureStartsWhenTheDisplayIsReady();
  theFirstSlotIsNowWithTheEarlyStart();
  aCompositorThatReportsTheWrongPeriodIsNotBelieved();
  aNewDisplayRearmsTheRefreshCheck();
  aRearmInATickKeepsThePicturesOwed();
  aRearmWithNoPacingIsRefusedAndChangesNothing();
  aRejectedCompositorFallsBackToTheExpectedRateWhenThePicturesShowIt();
  aRightCompositorIsNotDoubtedAndBadPicturesAreNoSample();
  aGpuBoundRunOnARightDisplayIsBelievedAndSaidOnce();
  aGpuBoundDisplayStepsDownToAnEvenRateAtATick();
  withoutTheCostTheSameRunIsRejectedAndOnlyAHandedLadderSteps();
  aDisplayThatHoldsItsRateIsNeverStepped();
  theGpuHavingRoomStepsBackUpToTheDisplaysRate();
  aRefreshRejectionTurnsTheLadderOffForGood();
  theMacsLadderProbesItsWayBackUp();
  aGpuBoundRunWithNoLadderIsStillRejected();
  aMachineBelowSixtyPicturesASecondStillStepsDown();
  theWaitForTheWayUpDoublesAcrossTheTop();
  anOccludedStretchIsNoMissingWindow();
  aCappedUncappedTimelineSpacesThePicturesAndNeverBursts();
  theCapRestartsAfterAPause();
  changePacingAfterASwitchKeepsTheFallbacksSourceAndMode();
  aDisplayBelowSixtyKeepsSixtyTicksThroughTheFallback();
  aPanelSlowerThanTheTimelineDropsOneSlotInAWhile();
  aPauseIsNeitherDroppedPicturesNorOwedTicks();
  timeoutsAreCountedAndAChangeOfPacingRestartsATick();
  if (g_failures == 0) std::printf("all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
