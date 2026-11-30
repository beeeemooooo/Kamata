#include "car_io.h"
#include "driver_globals.h"
#include "world_reader.h"

namespace kamata::v1 {

// sim::stepCarChase on the car in a0 (the field map: car_map.h; the game's words and the leader: driver_globals.h). The pulses it may set up (0x204DB8) are
// the stage's own calls.
void thunk_205af0(Call& call) {
  CarInFlight f(call, call.argument(0));
  sim::stepCarChase(
      f.car(), f.body(), globals::chaseConstants(call), globals::gameWorld(call), [&](std::int32_t node) { return globals::laneEntry(call, node); },
      [&](std::uint32_t other) { return globals::leaderCar(call, other); });
  f.flush();
}

}  // namespace kamata::v1
