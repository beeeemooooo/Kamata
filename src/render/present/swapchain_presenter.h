#pragma once
// The own-pacer presenter over a swap chain (PLAN 6.3, docs/behaviour/render-present.md 3): the `Presenter` of a window. Each picture it waits on the swap chain's
// frame-latency object, predicts the display time the picture will appear at, hands that to the pure pacer (`advancePacer`) and returns its decision; `target()` is the
// swap chain's current buffer; `endFrame` presents it.
//
// Where the display time comes from:
//  - `Display`: the compositor's refresh grid (`Swapchain::displayTiming`): the picture appears at the first refresh after now, except that a start too near a grid edge to be told by
//    the grid (Proton's grid is synthetic: render/present/plan/refresh_snap.h) takes the refresh that continues the pictures' own cadence. The pacing is chosen by the caller from
//    that grid's period (`choosePacing`).
//  - `Synthetic`: the presenter's own timeline on the clock, one `pacing.framePeriod` after the last, sleeping until each picture's slot (a window that is not shown has no
//    timing, and a run that asks for a rate gets exactly that rate). With `earlyStart` the picture may start as early as the last one's slot, so that the swap chain's wait decides
//    the start where it blocks (render-present.md 5b). Also the fallback, picture by picture, while the compositor gives no timing or says the window is occluded (a present that
//    is not shown returns at once: a pacer that only waited on presents would spin).
// A stall longer than a period moves the timeline on by whole periods, so the pacer counts the pictures lost and never compresses time.
//
// A compositor's refresh period can be wrong (render-present.md 5b). With a `refreshFallback` the presenter watches it (`RefreshMonitor`) and, when the pictures are not shown at the
// period it reports, switches for the rest of the session to the fallback's pacing on the own timeline, and tells the loop once through `FrameTiming::event`.
//
// The presenter does not know the flip times; a swap chain that does (Metal) gives them by the picture's number (`Swapchain::shownAt`) and the host's log writes them into the frame log's actual-time column; otherwise PresentMon is the arbiter of pacing and the column stays 0.
#include <cstdint>
#include <optional>
#include <vector>

#include "core/clock.h"
#include "render/present/plan/rate_stepper.h"
#include "render/present/plan/refresh_monitor.h"
#include "render/present/plan/refresh_snap.h"
#include "render/present/presenter.h"
#include "rhi/present/swapchain.h"

namespace kamata::render {

enum class TimingSource : std::uint8_t { Display, Synthetic };

// What the presenter switches to when the compositor's refresh period turns out not to be the one the pictures are shown at: the program's own timeline at `pacing`, presented in `mode`.
struct RefreshFallback {
  // The pacing for a rate the host expects the pictures to be shown at, when the compositor's period is not that rate (a compositor whose period drifts from a display mode that is right).
  struct ExpectedRate {
    core::Nanoseconds period = 0;   // the period the pictures are expected at
    Pacing pacing;                  // the program's own timeline at that period
  };
  // How far, in percent, a rejected window's measured interval may be from `ExpectedRate::period` for the expected rate to be taken.
  static constexpr std::int64_t kExpectedRatePercent = 2;

  Pacing pacing;
  rhi::PresentMode mode = rhi::PresentMode::NoSync;
  bool earlyStart = false;   // as `SwapchainPresenterConfig::earlyStart`
  // Taken instead of `pacing` when the rejected window's measured interval is within `kExpectedRatePercent` of its `period` (same present mode and early start); otherwise `pacing` is.
  std::optional<ExpectedRate> ifMeasured;
};

// The even rates a display-timed run can step down to (`RateStepper`; render-present.md 5g): for each level below the configured pacing's pictures to a tick, a Fixed pacing on the program's own timeline whose period
// is that many display periods, presented in `mode`. The configured pacing is the top level; a level is left for the next only at the start of a tick, so that the simulation's 60 ticks a second do not change.
struct RateLadder {
  std::vector<Pacing> lower;   // one per level below the top (framesPerTick descending, each a divisor of the top's)
  rhi::PresentMode mode = rhi::PresentMode::NoSync;
  bool earlyStart = true;      // as `SwapchainPresenterConfig::earlyStart`: the swap chain's wait paces the pictures on the own timeline
  RatePolicy policy;           // the stepper's rules (the default: Windows'; the Mac's probes its way up: `RatePolicy::probing`)
};

struct SwapchainPresenterConfig {
  Pacing pacing;                                       // from `choosePacing` (a display's rate or a rate asked for) or `fixedPacing`
  TimingSource source = TimingSource::Display;
  rhi::PresentMode mode = rhi::PresentMode::Sync;
  std::uint32_t frameWaitMs = 1000;                    // how long the latency wait may block; a timeout is counted and the picture goes on
  // How many refresh periods after the next refresh a picture really reaches the display: the compositor holds a windowed flip-model picture for them (observed with PresentMon on
  // the RTX 5070 Ti at 240 Hz, "Composed: Flip": 2.005 periods, 0.03 ms of spread). The predicted display time (the frame log's, and the pacing's alpha for rates that are not a whole
  // number of pictures to a tick) is the next refresh plus these. 0 on the program's own timeline, where no flip is waited for.
  std::uint32_t latencyPeriods = 0;
  // `Synthetic` only: a picture may start as early as the last one's slot, a period before its own. Set for a swap chain that is paced by the display's flips (NoSync on the own clock,
  // where the latency wait blocks); off where it does not pace the loop (a variable-refresh panel's tearing presents, which must start on the clock's slots).
  bool earlyStart = false;
  // `Synthetic` only: the timeline is a count of periods that the clock never limits (no sleep, and a slow picture is not a stall to jump over), so the pictures run as fast as the machine makes them
  // and the simulation steps a tick a picture; the display times are the game's own time, not the wall's (`--fast-forward`, a developer's run).
  bool unpaced = false;
  // Set: on `Display` timing the compositor's period is checked against the real time between pictures, and when it is not the display's the presenter switches to this.
  // Empty: the compositor is believed.
  std::optional<RefreshFallback> refreshFallback;
  // Set: on `Display` timing with a Fixed pacing of two or more pictures to a tick, the presenter steps down these levels when its pictures keep missing flips, and back up when the GPU has room.
  // Empty: the pacing is kept whatever the pictures do.
  std::optional<RateLadder> rateLadder;
};

class SwapchainPresenter final : public Presenter {
 public:
  // `chain` and `clock` must outlive the presenter. Throws std::invalid_argument for a pacing with no frame period (a configuration error, not a device failure).
  SwapchainPresenter(rhi::Swapchain& chain, core::WaitingClock& clock, const SwapchainPresenterConfig& config);

  FrameTiming beginFrame() override;
  rhi::Texture& target() override;
  void endFrame() override;
  // The loop idled and goes on: the timeline starts afresh at the next picture and the pacer restarts at a tick (`rebasePacer`), so that neither the jump across the pause nor the pictures it holds are
  // counted as dropped, nor owed as ticks by a pacing that catches up. The picture count goes on.
  void resume() override;

  // The display changed (another monitor, a new mode or refresh: render-present.md 5a, D2001): the presenter is configured afresh as a new one would be with `config` (the timing source, present
  // mode and pacing the host chose again from what the compositor says now), the refresh check starts afresh (a fallback the old display forced is forgotten, and may be forced again), the timeline and
  // the pacer restart at a tick; the picture count and the counters go on, except the rejected period, which belonged to the old display. Throws as the constructor does.
  void rearm(const SwapchainPresenterConfig& config);

  // The pacing is replaced, whatever the timing source and present mode in force (the configured ones, or the refresh fallback's after a switch), and the pacer restarts at a tick
  // (`rebasePacer`); the picture count goes on. After a switch it retunes the fallback's own-clock pacing; it never puts a display's pacing on the own timeline. (A new display is `rearm`.)
  void changePacing(const Pacing& pacing);

  // The time a picture took from its start to the GPU's end of it (`FrameLogRecord::gpuEndFromStartNs`), told by the loop's log when the GPU has finished it (a few pictures late). The refresh check and the rate
  // ladder read it as the machine's own time for a picture; never told, they decide on what the presenter sees alone.
  void noteGpuCost(core::Nanoseconds cost);

  // The pictures to a tick in force (the configured pacing's, or the ladder's level it stepped to).
  // (For the tests and the run's report; the loop does not read it.)
  std::uint32_t picturesPerTick() const { return active_.pacing.framesPerTick; }

  std::uint64_t pictures() const { return state_.frame; }         // decided so far
  std::uint64_t latencyTimeouts() const { return timeouts_; }     // latency waits that timed out
  std::uint64_t occludedPresents() const { return occluded_; }    // presents the system took and showed nothing of
  std::uint64_t syntheticPictures() const { return synthetic_; }  // pictures timed on the presenter's own timeline
  // The compositor's period that was found wrong, and the one measured instead (0 and 0: none was).
  core::Nanoseconds rejectedPeriod() const { return rejectedPeriod_; }
  core::Nanoseconds measuredPeriod() const { return measuredPeriod_; }

 private:
  // How the pictures are timed and presented now: the configuration, until a refresh switch replaces it. `config_` is the run's until `rearm` replaces it.
  struct Active {
    Pacing pacing;
    TimingSource source = TimingSource::Display;
    rhi::PresentMode mode = rhi::PresentMode::Sync;
    bool earlyStart = false;
    bool unpaced = false;
  };

  // The display time of the picture about to start: the compositor's grid, or the next time of the synthetic timeline (which sleeps until it).
  core::Nanoseconds predictDisplay(const rhi::DisplayTiming& timing);
  core::Nanoseconds nextOnTimeline();
  void switchToFallback();
  void applyStep();       // the rate ladder's pending move, at the start of a tick
  void observeSteps();    // the picture just presented, for the rate ladder
  void configure(const SwapchainPresenterConfig& config);   // config_ and active_ from `config`, after checking it

  rhi::Swapchain& chain_;
  core::WaitingClock& clock_;
  SwapchainPresenterConfig config_;   // the run's, until a display change (`rearm`) replaces it
  Active active_;
  PacerState state_;
  core::Nanoseconds planned_ = 0;       // the picture in progress's plan for the swap chain (`rhi::PresentPlan`): the refresh after the next one on the grid, or a slot of the own timeline; 0: none. Not the predicted display time
  std::uint64_t picture_ = 0;           // the picture in progress's number (`FrameTiming::frame`)
  core::Nanoseconds timeline_ = 0;      // the last display time the timeline gave
  bool timelineStarted_ = false;
  RefreshSnapHistory snap_;             // the last picture timed on the grid, for the start that is too near an edge to be told by the grid (plan/refresh_snap.h)
  bool lastOccluded_ = false;
  // The picture in progress, for the refresh monitor: set in `beginFrame`, read by `endFrame`.
  core::Nanoseconds lastStart_ = 0, lastReported_ = 0;
  bool lastWaited_ = false, lastDisplayTimed_ = false;
  RefreshMonitor monitor_;
  std::vector<PacingEvent> pendingEvents_;    // told with the next pictures, one each, oldest first (a step and a refresh notice can fall in one picture)
  bool switchPending_ = false;                // a Reject to apply before the next picture is timed
  bool switchToExpected_ = false;             // ... and it goes to the fallback's expected rate (`RefreshFallback::ifMeasured`), not its pacing
  RateStepper stepper_;                       // off unless the config has a ladder and a Fixed pacing on the display's timing; off for good after a refresh switch
  std::uint32_t stepTarget_ = 0;              // the level (pictures to a tick) the stepper decided on and the presenter has not reached yet: a move waits for the start of a tick
  std::optional<core::Nanoseconds> capStart_;   // `Pacing::minPicturePeriod`: the last picture's slot on the cap's grid
  core::Nanoseconds capLast_ = 0;               // when the last picture really started (the floor, `Pacing::tightestPicturePeriod`, counts from it)
  core::Nanoseconds rejectedPeriod_ = 0, measuredPeriod_ = 0;
  std::uint64_t timeouts_ = 0, occluded_ = 0, synthetic_ = 0;
};

}  // namespace kamata::render
