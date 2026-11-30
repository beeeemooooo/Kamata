#include <cstddef>

#include "atan_table_record.h"
#include "car_io.h"
#include "segment_record.h"
#include "step_globals.h"
#include "sim/road_stage.h"

namespace kamata::v1 {

// sim::stepRoadAlignment of the car in a0 (the field map: car_map.h): how it lies on the road, then the height under it, which is 0x20AD40 on
// the car's position and node (run through the registry between a flush and a reload, simstate.md 7.3; the stage does not hold the work record,
// which that function writes in guest memory). The road's angle is the word at +4 of the 0x28-byte record of the node in the table at gp - 0x5920.
// Globals: gp - 0x7D54 .. gp - 0x7D3C the limits, the offset and the wrap of the angle.
void thunk_203a80(Call& call) {
  constexpr std::uint32_t kPosition = KAMATA_GAME_OFFSET(kCarMap, sim::Car, carPosition);
  constexpr std::uint32_t kNode = KAMATA_GAME_OFFSET(kCarMap, sim::Car, node);
  const sim::RoadAlignmentConstants constants = globals::roadAlignmentConstants(call);
  const std::uint32_t car = call.argument(0);
  CarInFlight f(call, car);
  sim::stepRoadAlignment(
      f.car(), constants, atanTable(call), [&](std::int32_t node) { return segmentRoadAngle(call, node); },
      [&]() {
        f.flush();
        call.setArgument(0, car + kPosition);
        call.setArgument(1, call.readU32(car + kNode));
        call.call(0x20AD40);
        const float height = call.floatRegister(0);
        f.reload();
        return height;
      });
  f.flush();
}

}  // namespace kamata::v1
