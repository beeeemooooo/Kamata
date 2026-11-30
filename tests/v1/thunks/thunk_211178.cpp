#include "car_io.h"
#include "pedal_globals.h"
#include "sim/pedal_stage.h"
#include "world_reader.h"

namespace kamata::v1 {

// sim::stepCarThrottle on the car in a0 (the field map: car_map.h) and the pad word (a halfword) at the address in a1. Globals: the world (the time step)
// and the two divisors (pedal_globals.h).
void thunk_211178(Call& call) {
  CarInFlight f(call, call.argument(0));
  sim::stepCarThrottle(f.car(), call.readU16(call.argument(1)), globals::throttleConstants(call), globals::gameWorld(call));
  f.flush();
}

}  // namespace kamata::v1
