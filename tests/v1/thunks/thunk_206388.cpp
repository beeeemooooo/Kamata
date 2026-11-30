#include "car_io.h"
#include "driver_globals.h"

namespace kamata::v1 {

// sim::stepCarLookAhead on the car in a0 (the field map: car_map.h; the lane table, the course nodes and the game's words: driver_globals.h). On a course
// of no nodes the original takes break 7 after it has stored the clamped distance at +0xE78 (the division by the count comes later); the thunk traps before
// it stores anything (simstate 7.4: the trap ends the run, and the V0 fixture never has an empty course).
void thunk_206388(Call& call) {
  const sim::LookAheadGlobals globals = globals::lookAheadGlobals(call);
  if (globals.nodeCount == 0) {
    call.trap("break 7: the course has no nodes");
    return;
  }
  CarInFlight f(call, call.argument(0));
  sim::stepCarLookAhead(
      f.car(), globals, globals::timeStep(call), [&](std::int32_t i) { return globals::laneStep(call, i); },
      [&](std::int32_t i) { return readSegmentRecord(call, static_cast<std::uint32_t>(i)); });
  f.flush();
}

}  // namespace kamata::v1
