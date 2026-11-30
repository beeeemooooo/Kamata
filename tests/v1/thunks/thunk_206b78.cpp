#include "car_io.h"
#include "driver_globals.h"
#include "world_reader.h"
#include "sim/rev_band_stage.h"

namespace kamata::v1 {

// sim::stepCarRevBand on the car in a0 (the field map: car_map.h). The globals and the engine data's two floats are driver_globals.h's.
void thunk_206b78(Call& call) {
  CarInFlight f(call, call.argument(0));
  sim::stepCarRevBand(f.car(), f.body(), globals::gameWorld(call), [&](std::uint32_t engineData) { return globals::engineBand(call, engineData); });
  f.flush();
}

}  // namespace kamata::v1
