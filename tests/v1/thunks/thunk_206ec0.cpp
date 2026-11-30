#include "car_io.h"
#include "driver_globals.h"
#include "engine_data_map.h"
#include "world_reader.h"

namespace kamata::v1 {

// sim::stepCarDrivetrain on the car in a0 (the field map: car_map.h) and its engine data (engine_data_map.h): the over-rev countdown, the engine, the
// gearbox, the throttle and the brake, which the original calls through 0x211500, 0x2133E8, 0x212F38, 0x211178 and 0x211268 and the stage calls
// directly, then the clutch's torque and the launch assist. The game's words are driver_globals.h (drivetrainConstants) and world_reader.h; a gear outside the engine data's
// tables ends it with a trap, with what the stages before it stored stored.
void thunk_206ec0(Call& call) {
  CarInFlight f(call, call.argument(0));
  const sim::EngineData data = readEngineData(call, call.argument(0), f.body());
  const sim::GearTableRead read = sim::stepCarDrivetrain(f.car(), f.body(), data, globals::drivetrainConstants(call), globals::gameWorld(call),
                                                         [&](std::uint32_t record) { return globals::launchTuning(call, record); });
  f.flush();
  if (read == sim::GearTableRead::GearOutsideTables) call.trap("drivetrain: a gear is not one of the engine data's gears (the original would read the words after the table)");
}

}  // namespace kamata::v1
