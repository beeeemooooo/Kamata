#include "car_io.h"
#include "driver_globals.h"
#include "world_reader.h"

namespace kamata::v1 {

// sim::stepCarSwerve on the car in a0 (the field map: car_map.h; the course's nodes and the game's words: driver_globals.h). On a course of no nodes the
// original takes break 7 when it plans, before it stores anything; the stage returns false and the thunk traps (simstate 7.4).
void thunk_206898(Call& call) {
  CarInFlight f(call, call.argument(0));
  const bool done = sim::stepCarSwerve(
      f.car(), f.body(), globals::swerveConstants(call), globals::gameWorld(call), [&](std::uint32_t record) { return globals::lookAheadOf(call, record); },
      [&](std::int32_t node) { return globals::nodeLength(call, node); }, [&](std::int32_t node) { return globals::nodeAngle(call, node); });
  if (!done) {
    call.trap("break 7: the course has no nodes");
    return;
  }
  f.flush();
}

}  // namespace kamata::v1
