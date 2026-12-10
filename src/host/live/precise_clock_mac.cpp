#include <time.h>

#include <algorithm>
#include <cerrno>

#include "host/live/precise_clock.h"

// The Mac's wait (docs/status/k13/phase1.md, phase 3): `nanosleep` in slices, then a spin on the clock. `SteadyClock` reads libc++'s steady clock, which on this system is `CLOCK_MONOTONIC_RAW` (`mach_continuous_time`: it also counts the
// machine's sleep, unlike `mach_absolute_time`, `CLOCK_UPTIME_RAW` and `CACurrentMediaTime`, which the swap chain's times come in and are moved from), so the spin and the deadline are in one domain.
//
// Measured on the development Mac (M-series, K13 phase 3 review): a `nanosleep` wakes late by about half its length (the system's timer leeway), with 200 sleeps of 1 ms waking 0.52 ms late at the median and
// 0.55 ms at the 99th percentile (0.03 ms at best), and 15 ms sleeps 7.5 ms late. A single sleep to "1 ms short of the time" therefore overshot a 16.6 ms wait by 6.9 ms. So no slice is longer than `kSlice`
// (it wakes at most 0.6 ms late), and what is left under `kSpin`, which is more than that lateness, is spun: a slice never carries the wait past its time.

namespace kamata::host::live {

namespace {

// The part of a wait that is spun, not slept: above the 99th percentile of a slice's late wake-up (0.55 ms) with a pad.
constexpr core::Nanoseconds kSpin = 800'000;
// The longest sleep at one time: its late wake-up (about half of it) stays inside `kSpin`.
constexpr core::Nanoseconds kSlice = 1'000'000;

}  // namespace

PreciseClock::PreciseClock() = default;

PreciseClock::~PreciseClock() = default;

bool PreciseClock::highResolution() const { return true; }

void PreciseClock::sleepUntil(core::Nanoseconds time) {
  for (core::Nanoseconds left = time - now(); left > kSpin; left = time - now()) {
    const core::Nanoseconds sleep = std::min(left - kSpin, kSlice);
    timespec request{};
    request.tv_sec = static_cast<time_t>(sleep / 1'000'000'000);
    request.tv_nsec = static_cast<long>(sleep % 1'000'000'000);
    while (nanosleep(&request, &request) != 0 && errno == EINTR) {   // a signal: the rest of the sleep, as `request` now holds it
    }
  }
  while (now() < time) {   // the last stretch
#if defined(__aarch64__)
    asm volatile("yield");
#endif
  }
}

}  // namespace kamata::host::live
