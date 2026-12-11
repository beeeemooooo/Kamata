// The wake-up of the windowed run's clock (src/host/live/precise_clock.h): `sleepUntil` must return at the time asked for, not a scheduler tick after it. 300 waits of 1.7 ms each
// (a fraction of a 240 Hz picture); the median wake-up is within 0.25 ms of the time asked for (the pacing gate's budget is a motion error under 0.5 ms) and the 99th percentile is printed; the plain `SteadyClock` is measured beside it and printed for the record. A timing test: label timing, Release only (the build passes `--release`).
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "check.h"
#include "host/live/precise_clock.h"
#include "host/steady_clock.h"

int g_failures = 0;

using namespace kamata;

namespace {

std::vector<core::Nanoseconds> lateness(core::WaitingClock& clock, core::Nanoseconds wait = 1'700'000, int count = 300) {
  std::vector<core::Nanoseconds> late;
  for (int i = 0; i < count; ++i) {
    const core::Nanoseconds due = clock.now() + wait;
    clock.sleepUntil(due);
    late.push_back(clock.now() - due);
  }
  std::sort(late.begin(), late.end());
  return late;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc > 1 && std::strcmp(argv[1], "--release") != 0) {
    std::printf("not a release build: skipped\n");
    return 77;
  }
  host::live::PreciseClock precise;
  const auto late = lateness(precise);
  host::SteadyClock plain;
  const auto plainLate = lateness(plain);
  std::printf("precise clock: late by %.3f ms at the median, %.3f ms at the 99th percentile, %.3f ms at worst; the standard library's wait: %.3f ms, %.3f ms, %.3f ms\n",
              late[150] / 1e6, late[296] / 1e6, late.back() / 1e6, plainLate[150] / 1e6, plainLate[296] / 1e6, plainLate.back() / 1e6);
  CHECK(precise.highResolution());          // Windows 10 1803 and later have the timer: the precise path is what is measured
  CHECK(late[150] <= 250'000);              // the median within 0.25 ms; the 99th percentile (index 296 of 300) is printed: a loaded PC preempts a few waits, so it is not a bound
#if defined(__APPLE__)
  // The Mac's timer leeway grows with the length of a sleep (a 15 ms sleep woke 7.5 ms late): a picture's wait (16.6 ms) is measured too, and must end on time as the short one does.
  const auto longLate = lateness(precise, 16'600'000, 60);
  std::printf("precise clock, 16.6 ms waits: late by %.3f ms at the median, %.3f ms at worst\n", longLate[30] / 1e6, longLate.back() / 1e6);
  CHECK(longLate[30] <= 250'000);
#endif
  return g_failures == 0 ? 0 : 1;
}
