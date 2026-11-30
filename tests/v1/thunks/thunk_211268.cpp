#include "car_io.h"
#include "engine_data_map.h"
#include "pedal_globals.h"
#include "sim/pedal_stage.h"
#include "world_reader.h"

namespace kamata::v1 {

// sim::stepCarBrakeForce on the car in a0 (the field map: car_map.h), its engine data (engine_data_map.h; the whole record is read, the original reads
// the gain only while the force is enabled and the stage uses it only then) and the pad word (a halfword) at the address in a1. Globals: the world (the time step) and the three constants (pedal_globals.h).
void thunk_211268(Call& call) {
  CarInFlight f(call, call.argument(0));
  const sim::EngineData engine = readEngineData(call, call.argument(0), f.body());
  sim::stepCarBrakeForce(f.car(), engine, call.readU16(call.argument(1)), globals::brakeConstants(call), globals::gameWorld(call));
  f.flush();
}

}  // namespace kamata::v1
