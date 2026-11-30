#include "atan_table_record.h"
#include "car_io.h"
#include "course_globals.h"
#include "sim/lateral_push_stage.h"

namespace kamata::v1 {

// sim::stepLateralPush on the car in a0 (the field map: car_map.h). The constants are course_globals.h's.
void thunk_204a80(Call& call) {
  CarInFlight f(call, call.argument(0));
  sim::stepLateralPush(f.car(), f.body(), globals::lateralPushConstants(call), atanTable(call));
  f.flush();
}

}  // namespace kamata::v1
