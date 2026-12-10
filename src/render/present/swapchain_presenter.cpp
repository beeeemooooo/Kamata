#include "render/present/swapchain_presenter.h"

#include <algorithm>
#include <stdexcept>

#include "render/present/plan/refresh_snap.h"
#include "rhi/error.h"

namespace kamata::render {

namespace {
// The refreshes after the next one that a picture on the display's grid is planned for (`PresentPlan`): the picture is not ready for the next refresh, which the compositor is already preparing, but for the one after. Measured on the Apple M3 Pro
// at 120 Hz, 600-tick race at 1920 x 1080 in a window and in native full screen, the plan at the next refresh (0), the one after (1) and two after (2, the old plan: the prediction of two compositor periods): in a window the pictures were
// 99.9 % one period apart and 32.1 ms from start to shown whatever the plan (the pool of 3 drawables queues them); in full screen 0 and 2 gave 32.5 and 32.0 ms and 99.6 and 99.1 %, 1 gave 24.2 ms and 99.8 % (twice). docs/BASELINES.md, K13 re-review item 1.
constexpr core::Nanoseconds kPresentLeadPeriods = 1;
}  // namespace

SwapchainPresenter::SwapchainPresenter(rhi::Swapchain& chain, core::WaitingClock& clock, const SwapchainPresenterConfig& config) : chain_(chain), clock_(clock) { configure(config); }

void SwapchainPresenter::configure(const SwapchainPresenterConfig& config) {
  if (config.pacing.framePeriod <= 0) throw std::invalid_argument("the swap chain presenter needs a pacing with a frame period");
  if (config.unpaced && config.source != TimingSource::Synthetic) throw std::invalid_argument("an unpaced swap chain presenter is on its own timeline");
  config_ = config;
  active_.pacing = config_.pacing;
  active_.source = config_.source;
  active_.mode = config_.mode;
  active_.earlyStart = config_.earlyStart;
  active_.unpaced = config_.unpaced;
  capStart_.reset();
  stepTarget_ = 0;
  stepper_ = RateStepper();
  if (config_.rateLadder) {
    if (config_.source == TimingSource::Display && config_.pacing.kind == PacingKind::Fixed) stepper_ = RateStepper(config_.pacing.framesPerTick, config_.pacing.framePeriod, config_.rateLadder->policy);
    // The levels have one source of truth, the stepper's: the ladder must be exactly the divisors of the top's pictures to a tick below it, largest first, on the display's own period.
    std::vector<std::uint32_t> wanted;   // (a ladder on a pacing that cannot step, an own timeline or one picture to a tick, is ignored)
    for (std::uint32_t pictures = stepper_.enabled() ? stepper_.top() - 1 : 0; pictures >= 1; --pictures) {
      if (stepper_.top() % pictures == 0) wanted.push_back(pictures);
    }
    const auto& lower = config_.rateLadder->lower;
    bool same = !stepper_.enabled() || lower.size() == wanted.size();
    for (std::size_t k = 0; same && stepper_.enabled() && k < lower.size(); ++k) same = lower[k].framesPerTick == wanted[k] && lower[k].framePeriod == stepper_.periodAt(wanted[k]);
    if (!same) throw std::invalid_argument("the swap chain presenter's rate ladder is not the divisors of the pacing's pictures to a tick, each on the display's period");
  }
}

void SwapchainPresenter::rearm(const SwapchainPresenterConfig& config) {
  const Pacing before = active_.pacing;   // what was in force (a fallback's pacing, when the refresh check had switched)
  configure(config);
  monitor_ = RefreshMonitor();
  switchPending_ = false;
  switchToExpected_ = false;
  pendingEvents_.clear();
  rejectedPeriod_ = measuredPeriod_ = 0;
  lastOccluded_ = false;
  state_ = rebasePacer(state_, before, active_.pacing);   // the same pictures to a tick: the tick under way is finished, not cut short
  timelineStarted_ = false;
  snap_ = {};
}

core::Nanoseconds SwapchainPresenter::nextOnTimeline() {
  const core::Nanoseconds period = active_.pacing.framePeriod;
  const core::Nanoseconds now = clock_.now();
  if (!timelineStarted_) {
    timeline_ = now + (active_.earlyStart ? 0 : period);   // with the early start the first picture is due now: the slots that follow lead the display's flips, they do not wait for a phase of their own
    timelineStarted_ = true;
  } else {
    timeline_ += period;
    if (active_.unpaced) {   // game time only: nothing is waited for and nothing is a stall
      ++synthetic_;
      return timeline_;
    }
    // Behind by more than a period (a stall): jump to the grid's next time after now, so the pacer sees the missed pictures and the time never bunches up.
    if (timeline_ < now) timeline_ += ((now - timeline_ + period - 1) / period) * period;
  }
  // With the early start the clock only limits the rate: a picture may start as early as the last one's slot (a period before its own). When the swap chain's latency wait blocks, as it does
  // on a display that is shown, it decides the start, one flip after the last picture: the frame is then drawn and presented early in its period, with all the rest of it as slack for the
  // compositor. Sleeping until the slot itself would give the picture a phase of the program's own clock, unrelated to the flips, and one that lands near the compositor's deadline
  // loses a whole period each time it misses it (observed on the Steam Deck in game mode: a lock at 30 pictures a second). Where the wait does not pace the loop (tearing presents on a
  // variable-refresh panel, an occluded window) the start stays the slot's own.
  clock_.sleepUntil(active_.earlyStart ? timeline_ - period : timeline_);
  ++synthetic_;
  return timeline_;
}

core::Nanoseconds SwapchainPresenter::predictDisplay(const rhi::DisplayTiming& timing) {
  planned_ = 0;
  if (active_.pacing.kind == PacingKind::Uncapped) {
    // No grid and no slot: the picture is timed by the moment it starts. A present that is not shown returns at once, so while the window is occluded the loop is held to the game's own rate.
    if (lastOccluded_) clock_.sleepUntil(clock_.now() + kNanosecondsPerSecond / kTicksPerSecond);
    if (const core::Nanoseconds least = active_.pacing.minPicturePeriod; least > 0) {   // a cap (`--vrr`)
      // The picture starts on the cap's grid: `least` after the last one's slot (a sleep that overshoots does not add up), and never sooner than `tightest` after the last start (the overshoot of one sleep
      // must not make a pair of pictures faster than the panel can show). A late picture starts at once and the grid restarts from it: no burst follows a stall.
      const core::Nanoseconds now = clock_.now();
      if (capStart_) {
        const core::Nanoseconds grid = *capStart_ + least;
        const core::Nanoseconds due = std::max(grid, capLast_ + active_.pacing.tightestPicturePeriod);
        if (now < due) clock_.sleepUntil(due);
        capStart_ = now < grid ? grid : now;
      } else {
        capStart_ = now;
      }
      capLast_ = clock_.now();
    }
    return clock_.now();
  }
  if (active_.source == TimingSource::Synthetic || lastOccluded_ || !timing.valid) {
    snap_ = {};   // a picture not timed on the grid says nothing of the next one's cadence
    planned_ = nextOnTimeline();   // the slot of the own timeline is the plan
    return planned_;
  }
  // The grid's first refresh after the picture's start, except where the start is too near an edge for the grid to say (a grid that is not the display's: `snapToRefresh`).
  const core::Nanoseconds now = clock_.now();
  const core::Nanoseconds refresh = snapToRefresh(timing.nextRefreshAfter(now), timing.refreshPeriodNs, now, snap_);
  snap_ = {true, now, refresh, timing.refreshPeriodNs};
  planned_ = refresh + kPresentLeadPeriods * timing.refreshPeriodNs;   // what a swap chain that can time presents is told: not the prediction below (`--latency` follows what the compositor does, not what the picture is asked for)
  return refresh + static_cast<core::Nanoseconds>(config_.latencyPeriods) * timing.refreshPeriodNs;
}

void SwapchainPresenter::switchToFallback() {
  const RefreshFallback& fallback = *config_.refreshFallback;
  active_.pacing = switchToExpected_ ? fallback.ifMeasured->pacing : fallback.pacing;
  active_.source = TimingSource::Synthetic;
  active_.mode = fallback.mode;
  active_.earlyStart = fallback.earlyStart;
  active_.unpaced = false;
  state_ = rebasePacer(state_);
  timelineStarted_ = false;
  switchPending_ = false;
  switchToExpected_ = false;
  stepper_ = RateStepper();   // the pictures are on the own clock at the game's rate now: nothing to step
  stepTarget_ = 0;
  snap_ = {};
}

// The ladder's move at the start of a tick (the next picture is the tick's own, `state_.phase` 0): the level's pacing, on the display's timing again for the top, on the own timeline for the levels below.
// Every move restarts the pacer at a tick and the timeline, as a refresh switch does.
void SwapchainPresenter::applyStep() {
  const std::uint32_t target = stepTarget_;
  stepTarget_ = 0;
  const std::uint32_t from = active_.pacing.framesPerTick;
  const core::Nanoseconds before = active_.pacing.framePeriod;
  if (target == config_.pacing.framesPerTick) {
    const RateStepper kept = stepper_;   // (its hold and flap memory belong to the run, not to the configuration)
    configure(config_);   // the top level: the configuration's own (display timing, its present mode)
    stepper_ = kept;
    monitor_ = RefreshMonitor();   // the refresh check starts afresh on the display's timing: nothing it saw before the step applies
  } else {
    for (const Pacing& level : config_.rateLadder->lower) {
      if (level.framesPerTick != target) continue;
      active_.pacing = level;
      active_.source = TimingSource::Synthetic;
      active_.mode = config_.rateLadder->mode;
      active_.earlyStart = config_.rateLadder->earlyStart;
      active_.unpaced = false;
    }
  }
  state_ = rebasePacer(state_);
  timelineStarted_ = false;
  snap_ = {};
  capStart_.reset();
  stepper_.restartWindow();
  const PacingEventKind kind = target < from ? PacingEventKind::SteppedDown : stepper_.probing() ? PacingEventKind::ProbedUp : PacingEventKind::SteppedUp;
  pendingEvents_.push_back(PacingEvent{kind, before, active_.pacing.framePeriod});
}

FrameTiming SwapchainPresenter::beginFrame() {
  const bool waited = chain_.waitForFrame(config_.frameWaitMs);
  if (!waited) ++timeouts_;
  const core::Nanoseconds started = clock_.now();
  if (switchPending_) switchToFallback();
  else if (stepTarget_ != 0 && state_.phase == 0) applyStep();
  const rhi::DisplayTiming timing = active_.source == TimingSource::Display ? chain_.displayTiming() : rhi::DisplayTiming{};
  lastStart_ = started;
  lastWaited_ = waited;
  lastReported_ = timing.refreshPeriodNs;
  lastDisplayTimed_ = active_.source == TimingSource::Display && timing.valid && !lastOccluded_;
  const core::Nanoseconds predicted = predictDisplay(timing);
  const PacerStep step = advancePacer(active_.pacing, state_, predicted);
  state_ = step.next;
  FrameTiming result = step.timing;
  picture_ = result.frame;
  if (!pendingEvents_.empty()) {
    result.event = pendingEvents_.front();
    pendingEvents_.erase(pendingEvents_.begin());
  }
  return result;
}

void SwapchainPresenter::observeSteps() {
  if (!stepper_.enabled() || stepTarget_ != 0) return;   // a move waits for its tick
  if (lastOccluded_) {   // a window that is not shown has no flips to miss: the pictures it holds back are not a window's
    stepper_.restartWindow();
    return;
  }
  if (stepper_.observe(lastStart_) != RateMove::None) stepTarget_ = stepper_.picturesPerTick();
}

void SwapchainPresenter::noteGpuCost(core::Nanoseconds cost) {
  // The refresh check reads the cost as the machine's reason for long intervals only where the ladder can act on them (steps to a rate the machine holds): a run with no ladder (60, 144, 165 Hz, Wine, a
  // display with no level below) that the cost excused would stay on the display-timed path at the pictures' speed, where the old rejection kept the game at 60 ticks a second on the own clock.
  if (stepper_.enabled()) monitor_.noteCost(cost);
  stepper_.noteCost(cost);
}

rhi::Texture& SwapchainPresenter::target() {
  rhi::Texture* buffer = chain_.backBuffer();
  if (buffer == nullptr) rhi::fail(rhi::kLimitExceeded, "the swap chain has no back buffer", __FILE__, __LINE__);
  return *buffer;
}

void SwapchainPresenter::endFrame() {
  const core::Nanoseconds body = clock_.now() - lastStart_;   // the CPU time of the picture up to the present call: not the present, nor the GPU
  const rhi::PresentPlan plan{picture_, planned_};   // (a backend that cannot time a present ignores it; the shown time is asked for by the picture's number)
  lastOccluded_ = chain_.present(active_.mode, &plan) == rhi::PresentStatus::Occluded;
  if (lastOccluded_) ++occluded_;
  observeSteps();
  if (!config_.refreshFallback || active_.source != TimingSource::Display) return;
  RefreshObservation picture;
  picture.started = lastStart_;
  picture.body = body;
  picture.reported = lastReported_;
  picture.waited = lastWaited_;
  picture.shown = !lastOccluded_;
  picture.displayTimed = lastDisplayTimed_;
  const RefreshVerdict verdict = monitor_.observe(picture);
  if (verdict.kind == RefreshVerdictKind::Reject) {
    rejectedPeriod_ = lastReported_;
    measuredPeriod_ = verdict.measured;
    switchPending_ = true;
    const std::optional<RefreshFallback::ExpectedRate>& expected = config_.refreshFallback->ifMeasured;
    const core::Nanoseconds apart = expected ? (verdict.measured > expected->period ? verdict.measured - expected->period : expected->period - verdict.measured) : 0;
    switchToExpected_ = expected && expected->period > 0 && apart * 100 <= expected->period * RefreshFallback::kExpectedRatePercent;
    const Pacing& taken = switchToExpected_ ? expected->pacing : config_.refreshFallback->pacing;
    pendingEvents_.push_back(PacingEvent{PacingEventKind::RefreshRejected, lastReported_, verdict.measured, taken.framePeriod, switchToExpected_});
  } else if (verdict.kind == RefreshVerdictKind::InconclusiveLong) {
    pendingEvents_.push_back(PacingEvent{PacingEventKind::MultipleBelieved, lastReported_, verdict.measured});
  }
}

void SwapchainPresenter::resume() {
  state_ = rebasePacer(state_);
  timelineStarted_ = false;
  snap_ = {};
  capStart_.reset();
  stepper_.restartWindow();
}

void SwapchainPresenter::changePacing(const Pacing& pacing) {
  active_.pacing = pacing;
  state_ = rebasePacer(state_);
  timelineStarted_ = false;
  snap_ = {};
  capStart_.reset();
  stepper_ = RateStepper();   // a pacing the host chose: the ladder's levels were for the old one
  stepTarget_ = 0;
}

}  // namespace kamata::render
