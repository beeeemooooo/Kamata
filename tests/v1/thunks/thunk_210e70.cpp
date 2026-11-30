#include "car_io.h"
#include "handling_map.h"
#include "pedal_globals.h"
#include "sim/force_stage.h"

namespace kamata::v1 {

// sim::stepCarForceRatio on the car in a0 (the field map: car_map.h) and the handling data its `handling` word points at (handling_map.h). It
// reads the y and z lanes of the first wheel's spread input (the wheel record, wheel_map.h) and writes the car's `ratio` (+0xCA0). The scale is the
// float at gp - 0x7AAC (pedal_globals.h).
void thunk_210e70(Call& call) {
  CarInFlight f(call, call.argument(0));
  const sim::Handling handling = readHandling(call, call.argument(0), f.body());
  sim::stepCarForceRatio(f.car(), f.body(), handling, globals::forceLimitScale(call));
  f.flush();
}

}  // namespace kamata::v1
