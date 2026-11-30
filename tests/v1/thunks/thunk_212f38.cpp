#include "car_io.h"
#include "engine_data_map.h"
#include "engine_globals.h"
#include "sim/gearbox_stage.h"
#include "world_reader.h"

namespace kamata::v1 {

// sim::stepCarGearbox on the car in a0 (the field map: car_map.h) and its engine data (engine_data_map.h), with the pad word at the address in a1
// (read only in manual mode: bit 0x4000 is up, 0x8000 down). Globals: the world (the game mode word and the time step) and the five constants from gp - 0x7A20
// (engine_globals.h).
void thunk_212f38(Call& call) {
  CarInFlight f(call, call.argument(0));
  const sim::EngineData data = readEngineData(call, call.argument(0), f.body());
  sim::ShiftButtons buttons{};
  if (f.body().manual != 0) {
    const std::uint16_t pad = call.readU16(call.argument(1));
    buttons = {(pad & 0x4000u) != 0, (pad & 0x8000u) != 0};
  }
  if (sim::stepCarGearbox(f.car(), f.body(), data, globals::gearboxConstants(call), globals::gameWorld(call), buttons) == sim::GearTableRead::GearOutsideTables) {
    call.trap("gearbox: a gear is not one of the engine data's gears (the original would read the words after the table)");
    return;
  }
  f.flush();
}

}  // namespace kamata::v1
