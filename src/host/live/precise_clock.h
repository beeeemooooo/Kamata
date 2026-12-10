#pragma once
// The wall clock for the windowed run, with waits that wake when they should (K3 G slice 5). `SteadyClock::sleepUntil` sleeps with the standard library's timer, whose wake-up is
// a scheduler tick late (about 15 ms in the worst case, and the system gives a process with no visible window the coarsest timer): at 240 pictures a second a picture is 4.17 ms, so
// a late wake-up is a lost picture. This one waits on a high-resolution waitable timer (Windows 10 1803 and later) for all but the last 0.3 ms and spins the rest; on the Mac (precise_clock_mac.cpp) it sleeps with
// `nanosleep` to about 1 ms short of the time and spins the rest. The only platform code of the pacing; it lives with the window's.
#include "host/steady_clock.h"

namespace kamata::host::live {

class PreciseClock final : public core::WaitingClock {
 public:
  PreciseClock();   // not copyable or movable: it owns the timer
  ~PreciseClock() override;
  PreciseClock(const PreciseClock&) = delete;
  PreciseClock& operator=(const PreciseClock&) = delete;

  core::Nanoseconds now() const override { return clock_.now(); }
  bool readsHostSteadyClock() const override { return clock_.readsHostSteadyClock(); }
  // One thread at a time (the loop's): the timer is shared state.
  void sleepUntil(core::Nanoseconds time) override;

  // False when the system has no high-resolution timer and the waits are the standard library's (coarse): the run says so. Always true on the Mac.
  bool highResolution() const;

 private:
  SteadyClock clock_;
#ifdef _WIN32
  void* timer_ = nullptr;   // a high-resolution waitable timer (HANDLE); null when the system has none: the standard library's wait is used
#endif
};

}  // namespace kamata::host::live
