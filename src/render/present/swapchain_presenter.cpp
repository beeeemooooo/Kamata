#include "render/present/swapchain_presenter.h"

#include <algorithm>
#include <stdexcept>

#include "render/present/plan/refresh_snap.h"
#include "rhi/error.h"

namespace kamata::render {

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
}

void SwapchainPresenter::rearm(const SwapchainPresenterConfig& config) {
  const Pacing before = active_.pacing;   // what was in force (a fallback's pacing, when the refresh check had switched)
  configure(config);
  monitor_ = RefreshMonitor();
  switchPending_ = false;
  pendingEvent_.reset();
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
  if (active_.pacing.kind == PacingKind::Uncapped) {
    // No grid and no slot: the picture is timed by the moment it starts. A present that is not shown returns at once, so while the window is occluded the loop is held to the game's own rate.
    if (lastOccluded_) clock_.sleepUntil(clock_.now() + kNanosecondsPerSecond / kTicksPerSecond);
    return clock_.now();
  }
  if (active_.source == TimingSource::Synthetic || lastOccluded_ || !timing.valid) {
    snap_ = {};   // a picture not timed on the grid says nothing of the next one's cadence
    return nextOnTimeline();
  }
  // The grid's first refresh after the picture's start, except where the start is too near an edge for the grid to say (a grid that is not the display's: `snapToRefresh`).
  const core::Nanoseconds now = clock_.now();
  const core::Nanoseconds refresh = snapToRefresh(timing.nextRefreshAfter(now), timing.refreshPeriodNs, now, snap_);
  snap_ = {true, now, refresh, timing.refreshPeriodNs};
  return refresh + static_cast<core::Nanoseconds>(config_.latencyPeriods) * timing.refreshPeriodNs;
}

void SwapchainPresenter::switchToFallback() {
  const RefreshFallback& fallback = *config_.refreshFallback;
  active_.pacing = fallback.pacing;
  active_.source = TimingSource::Synthetic;
  active_.mode = fallback.mode;
  active_.earlyStart = fallback.earlyStart;
  active_.unpaced = false;
  state_ = rebasePacer(state_);
  timelineStarted_ = false;
  switchPending_ = false;
  snap_ = {};
}

FrameTiming SwapchainPresenter::beginFrame() {
  const bool waited = chain_.waitForFrame(config_.frameWaitMs);
  if (!waited) ++timeouts_;
  const core::Nanoseconds started = clock_.now();
  if (switchPending_) switchToFallback();
  const rhi::DisplayTiming timing = active_.source == TimingSource::Display ? chain_.displayTiming() : rhi::DisplayTiming{};
  lastStart_ = started;
  lastWaited_ = waited;
  lastReported_ = timing.refreshPeriodNs;
  lastDisplayTimed_ = active_.source == TimingSource::Display && timing.valid && !lastOccluded_;
  const core::Nanoseconds predicted = predictDisplay(timing);
  const PacerStep step = advancePacer(active_.pacing, state_, predicted);
  state_ = step.next;
  FrameTiming result = step.timing;
  if (pendingEvent_) {
    result.event = *pendingEvent_;
    pendingEvent_.reset();
  }
  return result;
}

rhi::Texture& SwapchainPresenter::target() {
  rhi::Texture* buffer = chain_.backBuffer();
  if (buffer == nullptr) rhi::fail(rhi::kLimitExceeded, "the swap chain has no back buffer", __FILE__, __LINE__);
  return *buffer;
}

void SwapchainPresenter::endFrame() {
  const core::Nanoseconds body = clock_.now() - lastStart_;   // the CPU time of the picture up to the present call: not the present, nor the GPU
  lastOccluded_ = chain_.present(active_.mode) == rhi::PresentStatus::Occluded;
  if (lastOccluded_) ++occluded_;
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
    pendingEvent_ = PacingEvent{PacingEventKind::RefreshRejected, lastReported_, verdict.measured};
  } else if (verdict.kind == RefreshVerdictKind::InconclusiveLong) {
    pendingEvent_ = PacingEvent{PacingEventKind::MultipleBelieved, lastReported_, verdict.measured};
  }
}

void SwapchainPresenter::resume() {
  state_ = rebasePacer(state_);
  timelineStarted_ = false;
  snap_ = {};
}

void SwapchainPresenter::changePacing(const Pacing& pacing) {
  active_.pacing = pacing;
  state_ = rebasePacer(state_);
  timelineStarted_ = false;
  snap_ = {};
}

}  // namespace kamata::render
