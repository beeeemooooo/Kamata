#include "host/live/precise_clock.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace kamata::host::live {

namespace {

// The part of a wait that is spun, not slept: the timer's wake-up is within this of the time asked for.
constexpr core::Nanoseconds kSpin = 300'000;

}  // namespace

PreciseClock::PreciseClock() { timer_ = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, SYNCHRONIZE | TIMER_MODIFY_STATE); }

bool PreciseClock::highResolution() const { return timer_ != nullptr; }

PreciseClock::~PreciseClock() {
  if (timer_ != nullptr) CloseHandle(timer_);
}

void PreciseClock::sleepUntil(core::Nanoseconds time) {
  if (timer_ == nullptr) {   // an older system: the standard library's wait, as good as it is
    clock_.sleepUntil(time);
    return;
  }
  for (core::Nanoseconds left = time - now(); left > kSpin; left = time - now()) {
    LARGE_INTEGER due;
    due.QuadPart = -((left - kSpin) / 100);   // relative, in 100 ns units
    // A timer that cannot be armed or waited on is no better than the standard library's wait, which finishes this one: never a spin for the whole of it.
    if (!SetWaitableTimer(timer_, &due, 0, nullptr, nullptr, FALSE) || WaitForSingleObject(timer_, INFINITE) != WAIT_OBJECT_0) {
      clock_.sleepUntil(time);
      return;
    }
  }
  while (now() < time) YieldProcessor();   // the last stretch
}

}  // namespace kamata::host::live
