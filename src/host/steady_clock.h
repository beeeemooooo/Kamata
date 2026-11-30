#pragma once
// The wall clock, the host's implementation of `core::WaitingClock` (the loop and the load's timing are handed one; nothing below the host reads it).
#include <chrono>
#include <thread>

#include "core/clock.h"

namespace kamata::host {

class SteadyClock final : public core::WaitingClock {
 public:
  core::Nanoseconds now() const override {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
  }

  bool readsHostSteadyClock() const override { return true; }

  // Sleeps most of the wait and spins the last part. **Coarse:** the standard library's sleep wakes up to a scheduler tick (15 ms measured) late, so the windowed run uses
  // `live::PreciseClock`; this wait is for a system with no high-resolution timer and for the runs that never wait.
  void sleepUntil(core::Nanoseconds time) override {
    constexpr core::Nanoseconds kSpin = 300'000;
    for (core::Nanoseconds left = time - now(); left > 0; left = time - now()) {
      if (left > kSpin) std::this_thread::sleep_for(std::chrono::nanoseconds(left - kSpin));
    }
  }
};

}  // namespace kamata::host
