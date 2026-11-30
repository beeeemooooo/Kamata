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

RefreshVerdict RefreshMonitor::window() {
  count_ = 0;
  std::array<core::Nanoseconds, kWindow> sorted = window_;
  std::sort(sorted.begin(), sorted.end());
  RefreshVerdict verdict;
  verdict.measured = sorted[kWindow / 2];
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
  verdict.kind = ++disagreeing_ >= kRejectWindows ? RefreshVerdictKind::Reject : RefreshVerdictKind::Pending;   // one window against the period is not yet a verdict
  return verdict;
}

}  // namespace kamata::render
