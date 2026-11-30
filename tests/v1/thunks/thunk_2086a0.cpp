#include "world_reader.h"
#include "step_globals.h"
#include "atan_table_record.h"
#include "car_io.h"
#include "sim/ground_stage.h"
#include "wheel_fields.h"
#include "wheel_map.h"
#include "world_globals.h"

namespace kamata::v1 {

// sim::stepWheelsOnGround for the car in a0 (the field maps: car_map.h, wheel_map.h). The placing of a wheel (0x208308) and the
// spring code (0x2084D0) run through the registry between a flush and a reload (simstate.md 7.3). The game's values: gp - 0x7B90 the speed from
// which the wheels roughen, gp - 0x7B8C, gp - 0x7B88 and gp - 0x7B84 the chance and the two scales, the time step, gp - 0x7A5C the divisor of the car's random
// stream and the course's surface word are the world's.
void thunk_2086a0(Call& call) {
  const std::uint32_t car = call.argument(0);
  CarInFlight f(call, car);
  const sim::WheelsGroundConstants setup = globals::wheelsGroundConstants(call);
  const sim::World world = globals::gameWorld(call);
  const auto callWheel = [&](std::uint32_t function, std::size_t index) {
    f.flush();
    call.setArgument(0, car);
    call.setArgument(1, wheelRecordOf(car, static_cast<int>(index)));
    call.call(function);
    f.reload();
  };
  sim::stepWheelsOnGround(f.car(), f.body(), setup, world, atanTable(call), [&](std::size_t index) { callWheel(0x208308, index); },
                          [&](std::size_t index) { callWheel(0x2084D0, index); });
  f.flush();
}

}  // namespace kamata::v1
