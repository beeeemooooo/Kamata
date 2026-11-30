#include "car_io.h"
#include "driver_globals.h"
#include "sim/gap_stage.h"

namespace kamata::v1 {

// sim::pickCarGap on the car in a0 with the output at a1 (a float and a word set to 1 when there is an aim); v0 is 1 when there is (the field
// map: car_map.h; the lane table and the course nodes: driver_globals.h). The generated function also holds an unreferenced function from
// 0x205520 on (136 instructions): it is dead and not ported. More cars in the way than the car keeps (two) cannot happen and is a violation.
void thunk_205348(Call& call) {
  const std::uint32_t out = call.argument(1);
  CarInFlight f(call, call.argument(0));
  if (f.car().carsInWay > sim::kMaxCarsInWay) {
    call.trap("205348: more cars in the way than the car keeps");
    return;
  }
  const std::optional<float> aim = sim::pickCarGap(
      f.car(), [&](std::int32_t node) { return globals::laneCenter(call, node); }, [&](std::int32_t node) { return globals::nodeRoom(call, node); });
  call.setResult(aim ? 1 : 0);
  if (!aim) return;
  call.writeFloat(out, *aim);
  call.writeU32(out + 4, 1);
}

}  // namespace kamata::v1
