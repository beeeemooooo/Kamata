#pragma once
// The injected clock (PLAN 6: no code that decides anything reads the wall clock itself; the loop is handed one). Times are whole nanoseconds from an
// origin the clock chooses. The wall-clock implementation is the host's; the counter clock below is the deterministic mode's and the tests' (PLAN 7.1:
// `--deterministic` runs on a counter, so a replay reproduces the run, pictures included).
#include <cstdint>

namespace kamata::core {

using Nanoseconds = std::int64_t;

class Clock {
 public:
  virtual ~Clock() = default;
  virtual Nanoseconds now() const = 0;
  // Whether `now` is the host's steady clock (`std::chrono::steady_clock`, the performance counter on Windows), the one the GPU's clock calibration relates its stamps to (K10 deck pacing): then a time of this clock and
  // a time the device reports on the host's clock are comparable. False for a counter that moves only when it is told to.
  virtual bool readsHostSteadyClock() const { return false; }
};

// A clock the loop can also wait on: `sleepUntil` returns when the clock reads `time` or later (at once if it already does). The wall clock's waits are the host's; a counter-based
// stand-in in a test advances itself.
class WaitingClock : public Clock {
 public:
  virtual void sleepUntil(Nanoseconds time) = 0;
};

// A clock that moves only when it is told to.
class CounterClock final : public Clock {
 public:
  explicit CounterClock(Nanoseconds start = 0) : now_(start) {}
  Nanoseconds now() const override { return now_; }
  void advance(Nanoseconds elapsed) { now_ += elapsed; }

 private:
  Nanoseconds now_;
};

}  // namespace kamata::core
