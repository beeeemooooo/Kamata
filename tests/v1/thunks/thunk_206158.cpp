#include "car_io.h"
#include "globals_fields.h"
#include "sim/pulse_stage.h"

namespace kamata::v1 {

// sim::stepCarPulse on the car in a0 (the field map: car_map.h). The time step is gp - 0x590C.
void thunk_206158(Call& call) {
  CarInFlight f(call, call.argument(0));
  sim::stepCarPulse(f.car(), globals::timeStep(call));
  f.flush();
}

}  // namespace kamata::v1
