#include "atan_table_record.h"
#include "car_io.h"
#include "sim/attitude_stage.h"

namespace kamata::v1 {

// sim::stepCarAttitude on the car in a0 (the field map: car_map.h).
void thunk_203398(Call& call) {
  CarInFlight f(call, call.argument(0));
  sim::stepCarAttitude(f.car(), atanTable(call));
  f.flush();
}

}  // namespace kamata::v1
