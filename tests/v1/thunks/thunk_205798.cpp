#include "car_io.h"
#include "driver_globals.h"

namespace kamata::v1 {

// sim::stepCarAvoid on the car in a0 (the field map: car_map.h; the lane table, the course nodes, the game's scales and the cars of the two lists:
// driver_globals.h). The pulse it may set up (0x204DB8) is the stage's own call.
void thunk_205798(Call& call) {
  CarInFlight f(call, call.argument(0));
  sim::stepCarAvoid(
      f.car(), f.body(), globals::avoidGlobals(call), globals::timeStep(call), [&](std::int32_t node) { return globals::laneEntry(call, node); },
      [&](std::int32_t node) { return globals::nodeRoom(call, node); }, [&](std::uint32_t other) { return globals::neighbourCar(call, other); });
  f.flush();
}

}  // namespace kamata::v1
