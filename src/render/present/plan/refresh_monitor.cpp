#include "render/present/plan/refresh_monitor.h"

#include <algorithm>
#include <cstdlib>

#include "core/contract.h"

namespace kamata::render {

RefreshVerdict RefreshMonitor::observe(const RefreshObservation& picture) {
  if (picture.displayTimed && picture.reported <= 0) core::contractViolation("RefreshMonitor::observe: a display-timed picture has no reported period");
  if (picture.displayTimed && picture.reported != reported_) {   // the first display, or another one: nothing measured before applies
    reported_ = picture.reported;
    count_ = 0;
    disagreeing_ = 0;
    inconclusive_ = 0;
    lastClean_ = false;
  }
  RefreshVerdict verdict;
  // An interval counts when both of its pictures started when the display was ready: this one waited and was timed on the display's grid, and the last was clean.
  if (picture.displayTimed && picture.waited && lastClean_) {
    window_[count_++] = picture.started - lastStart_;
    if (count_ == kWindow) verdict = window();
  }
  lastStart_ = picture.started;
  lastClean_ = picture.displayTimed && picture.waited && picture.shown && picture.body * 2 < picture.reported;
  return verdict;
}

void RefreshMonitor::noteCost(core::Nanoseconds cost) {
  if (cost <= 0) return;
  costs_[costNext_] = cost;
  costNext_ = (costNext_ + 1) % kWindow;
  if (costCount_ < kWindow) ++costCount_;
}

core::Nanoseconds RefreshMonitor::medianCost() const {
  if (costCount_ < kWindow / 2) return 0;   // too few to say
  std::array<core::Nanoseconds, kWindow> sorted = costs_;
  std::sort(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(costCount_));
  return sorted[costCount_ / 2];
}

RefreshVerdict RefreshMonitor::window() {
  count_ = 0;
  std::array<core::Nanoseconds, kWindow> sorted = window_;
  std::sort(sorted.begin(), sorted.end());
  RefreshVerdict verdict;
  verdict.measured = sorted[kWindow / 2];
  verdict.cost = medianCost();
  // A whole number of reported periods (two or more) is what a picture waits when the GPU, not the display, is the limit: each picture then misses flips. It says nothing against the reported
  // period, so the window decides nothing and the count of disagreeing windows starts again.
  const std::int64_t multiple = (verdict.measured + reported_ / 2) / reported_;
  if (multiple >= 2 && std::abs(verdict.measured - multiple * reported_) * 100 <= multiple * reported_ * kTolerancePercent) {
    disagreeing_ = 0;
    verdict.multiple = multiple;
    verdict.kind = ++inconclusive_ == kLongInconclusive ? RefreshVerdictKind::InconclusiveLong : RefreshVerdictKind::Inconclusive;
    return verdict;
  }
  inconclusive_ = 0;
  if (std::abs(verdict.measured - reported_) * 100 <= reported_ * kTolerancePercent) {
    disagreeing_ = 0;
    verdict.kind = RefreshVerdictKind::Agrees;
    return verdict;
  }
  // The pictures are late, not the display's period wrong: the machine's own time for a picture (its GPU's end, from the picture's start) explains the interval. The display can flip no faster than it reports,
  // and a picture that takes longer is shown when it is done (a display that flips on a late picture, as the owner's does: continuous intervals, no whole multiple). A compositor that lies gives intervals the
  // machine's time does not explain (a cheap picture shown every 16.7 ms is waiting for a display that is slower than reported). Intervals that are a whole number of periods, the mix a fixed display gives
  // when pictures miss flips, are already decided above by their median (a window whose intervals are on the grid has a median on it).
  if (verdict.measured > reported_ && verdict.cost > 0 && verdict.cost * 100 >= verdict.measured * kBoundCostPercent) {
    disagreeing_ = 0;
    verdict.kind = RefreshVerdictKind::Bound;
    return verdict;
  }
  verdict.kind = ++disagreeing_ >= kRejectWindows ? RefreshVerdictKind::Reject : RefreshVerdictKind::Pending;   // one window against the period is not yet a verdict
  return verdict;
}

}  // namespace kamata::render
