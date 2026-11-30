#include "atan_table_record.h"
#include "car_io.h"
#include "sim/wheel_stage.h"

namespace kamata::v1 {

// sim::stepSpreadOverWheels on the car in a0 (the field map: car_map.h).
void thunk_207f38(Call& call) {
  CarInFlight f(call, call.argument(0));
  sim::stepSpreadOverWheels(f.car(), f.body(), atanTable(call));
  f.flush();
}

}  // namespace kamata::v1
