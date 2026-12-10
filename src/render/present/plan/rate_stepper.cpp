#include "render/present/plan/rate_stepper.h"

#include <algorithm>

namespace kamata::render {

RateStepper::RateStepper(std::uint32_t top, core::Nanoseconds displayPeriod, const RatePolicy& policy) : policy_(policy) {
  if (top < 2 || displayPeriod <= 0) return;   // nothing below one picture to a tick: off
  top_ = level_ = top;
  displayPeriod_ = displayPeriod;
}

std::uint32_t RateStepper::lower() const {
  for (std::uint32_t pictures = level_ - 1; pictures >= 1; --pictures) {
    if (top_ % pictures == 0) return pictures;
  }
  return 0;
}

std::uint32_t RateStepper::higher() const {
  for (std::uint32_t pictures = level_ + 1; pictures <= top_; ++pictures) {
    if (top_ % pictures == 0) return pictures;
  }
  return 0;
}

void RateStepper::noteCost(core::Nanoseconds cost) {
  if (cost > 0 && costCount_ < kMostCosts) costs_[costCount_++] = cost;
}

void RateStepper::restartWindow() {
  windowOpen_ = false;
  pictures_ = 0;
  costCount_ = 0;
  missing_ = roomy_ = 0;
  if (probing_) warmLeft_ = policy_.probeWarmWindows;   // a probe interrupted (a pause, a rebased timeline) ramps up again
}

core::Nanoseconds RateStepper::costPercentile(unsigned percent) const {
  if (costCount_ < kLeastCosts) return 0;
  std::array<core::Nanoseconds, kMostCosts> sorted = costs_;
  const auto at = sorted.begin() + static_cast<std::ptrdiff_t>(costCount_ * percent / 100);
  std::nth_element(sorted.begin(), at, sorted.begin() + static_cast<std::ptrdiff_t>(costCount_));
  return *at;
}

bool RateStepper::hasRoom() const {
  const std::uint32_t above = higher();
  const core::Nanoseconds p95 = costPercentile(95);
  return above != 0 && p95 > 0 && p95 * 100 <= periodAt(above) * kRoomPercent;
}

// The machine is what is slow: the median picture's cost is a good part of this level's period. A load or a scene change that stalls the loop for a second or two (owner's attract loop, 2026-12-01: 87 to
// 178 pictures of 240 for two seconds, GPU median 0.3 ms) has cheap pictures and a few very long ones.
bool RateStepper::isBusy() const {
  const core::Nanoseconds median = costPercentile(50);
  return median > 0 && median * 100 >= periodAt(level_) * kBusyPercent;
}

RateMove RateStepper::observe(core::Nanoseconds now) {
  if (!enabled()) return RateMove::None;
  if (!windowOpen_) {
    windowOpen_ = true;
    windowStart_ = now;
    pictures_ = 0;
    costCount_ = 0;
  }
  ++pictures_;
  if (now - windowStart_ < kWindow) return RateMove::None;
  return close(now);
}

RateMove RateStepper::close(core::Nanoseconds now) {
  windowOpen_ = false;
  // The flips the window held at this level's period, against the pictures that were drawn: the machine misses a flip for each picture it was not ready with (whether or not the display, being variable, then
  // flipped on the picture's completion: the game's ticks follow the pictures, 41 a second at 165 pictures a second of a 240 Hz pacing).
  const std::uint64_t expected = static_cast<std::uint64_t>((now - windowStart_) / periodAt(level_));
  // A window that is mostly a stall (the start-up, a load: a second that holds a fraction of its pictures) says nothing of the rate the machine can hold: it counts as neither missing nor roomy.
  // (Measured against the game's own 60 a second, not the level's: at the top of 240 Hz a machine that makes 55 a second is slow, not stalled.)
  const std::uint64_t floor = static_cast<std::uint64_t>((now - windowStart_) / periodAt(1));
  if (pictures_ * kLeastShare < floor) {
    costCount_ = 0;
    missing_ = roomy_ = 0;
    return RateMove::None;
  }
  // Short of pictures, and busy: the machine cannot hold the level. Short of pictures with cheap pictures (or no costs told): a hitch of a load or a scene change, which proves nothing of the level either way.
  const bool short_ = pictures_ * 100 < expected * (100 - kMissPercent);
  const bool missing = short_ && isBusy();
  // Room for the level above: its p95 cost fits the level above's period (the default policy), or, with the probe policy, the window simply held this level (the cost at a lower level is the GPU's lower
  // clock's, not the machine's: the probe asks the level above itself).
  const bool roomy = !short_ && higher() != 0 && (policy_.probe || hasRoom());
  costCount_ = 0;
  // A probe: its first windows are the GPU clock's ramp and not judged; then the first window that holds the level keeps it, and one that misses undoes it at once (a hitch's window decides nothing).
  bool probeFailed = false;
  if (probing_) {
    if (warmLeft_ > 0) {
      --warmLeft_;
      missing_ = roomy_ = 0;
      return RateMove::None;
    }
    if (missing) probeFailed = true;
    else if (!short_) probing_ = false;
  }
  missing_ = missing ? missing_ + 1 : 0;
  roomy_ = roomy ? roomy_ + 1 : 0;
  if ((missing_ >= policy_.downWindows || probeFailed) && lower() != 0) {
    // A step down soon after a step up (a failed probe, or a level that held for a few seconds): the two rates are about the machine's limit, and the way back up waits longer each time.
    if (everUp_ && now - lastUp_ < static_cast<core::Nanoseconds>(policy_.flapSeconds) * kWindow) hold_ = std::min(hold_ * 2, kMostHold);
    else if (!everUp_ || now - lastUp_ >= static_cast<core::Nanoseconds>(policy_.forgetSeconds) * kWindow) hold_ = kBaseHold;
    level_ = lower();
    missing_ = roomy_ = 0;
    probing_ = false;
    return RateMove::Down;
  }
  if (roomy_ >= hold_) {
    level_ = higher();
    lastUp_ = now;
    everUp_ = true;
    missing_ = roomy_ = 0;
    probing_ = policy_.probe;
    warmLeft_ = policy_.probeWarmWindows;
    return RateMove::Up;
  }
  return RateMove::None;
}

}  // namespace kamata::render
