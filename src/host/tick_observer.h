#pragma once
// Whoever wants to know what a race tick did, besides the loop that ran it: the recorder of the run and the controller's motors are two (`tick_observers.h`). The loop calls every observer after each race
// tick that ran, in order, and `stopped` once on every way out of the loop. An observer reads the result; the recorder alone holds the session and the source (const), to take the race's start words at its first tick (`SessionRecorder`).
#include "host/tick_step.h"

namespace kamata::host {

class TickObserver {
 public:
  virtual ~TickObserver() = default;
  virtual void afterRaceTick(const TickResult& tick) = 0;
  virtual void stopped() = 0;
};

}  // namespace kamata::host
