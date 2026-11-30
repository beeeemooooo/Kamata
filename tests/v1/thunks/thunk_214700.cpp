#include "globals_fields.h"
#include "sim/race_setup.h"
#include "thunk.h"

namespace kamata::v1 {

// The race clock in milliseconds from the limit in a0 and the length of a tick (the float at gp - 0x590C); the result is returned in v0.
void thunk_214700(Call& call) {
  call.setResult(sim::raceClockMilliseconds(static_cast<std::int32_t>(call.argument(0)), globals::timeStep(call)));
}

}  // namespace kamata::v1
