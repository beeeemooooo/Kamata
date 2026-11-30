#include "car_io.h"
#include "engine_data_map.h"
#include "engine_globals.h"
#include "sim/engine_stage.h"
#include "world_reader.h"

namespace kamata::v1 {

// sim::stepCarEngine on the car in a0 (the field map: car_map.h) and its engine data (engine_data_map.h). It writes every word of the car from
// the revs (+0xD10) to the driven speed (+0xD38), and the slip rate (+0xD54). Globals: the world (the game mode word and the time step) and the fifteen
// constants from gp - 0x7A0C (engine_globals.h).
void thunk_2133e8(Call& call) {
  CarInFlight f(call, call.argument(0));
  const sim::EngineData data = readEngineData(call, call.argument(0), f.body());
  if (sim::stepCarEngine(f.car(), data, globals::engineConstants(call), globals::gameWorld(call)) == sim::GearTableRead::GearOutsideTables) {
    call.trap("engine: the car's gear is not one of the engine data's gears (the original would read the words after the table)");
    return;
  }
  f.flush();
}

}  // namespace kamata::v1
