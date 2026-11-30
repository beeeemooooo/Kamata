#include "car_io.h"
#include "driver_globals.h"
#include "world_reader.h"

namespace kamata::v1 {

// sim::stepCarDriverInput on the car in a0 (the field map: car_map.h; the four floats of the throttle rules and the swerve planner's words:
// driver_globals.h). The swerve planner (0x206898) is the stage's own call; a course of no nodes ends it before the pad word is stored.
void thunk_206c98(Call& call) {
  CarInFlight f(call, call.argument(0));
  const bool done = sim::stepCarDriverInput(
      f.car(), f.body(), globals::driverInputConstants(call), globals::gameWorld(call), [&](std::uint32_t record) { return globals::lookAheadOf(call, record); },
      [&](std::int32_t node) { return globals::nodeLength(call, node); }, [&](std::int32_t node) { return globals::nodeAngle(call, node); });
  if (!done) {
    call.trap("break 7: the course has no nodes");
    return;
  }
  f.flush();
}

}  // namespace kamata::v1
