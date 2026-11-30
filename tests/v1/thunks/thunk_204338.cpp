#include "car_io.h"
#include "course_globals.h"
#include "node_state_record.h"
#include "world_reader.h"
#include "sim/node_stage.h"

namespace kamata::v1 {

// sim::stepCarDetour on the car in a0 (the field map: car_map.h). The globals are course_globals.h's; the second word is
// 0x20DF30's mode 1.
void thunk_204338(Call& call) {
  CarInFlight f(call, call.argument(0));
  sim::stepCarDetour(
      f.car(), f.body(), globals::detourConstants(call), globals::gameWorld(call), [&](std::int32_t node) { return globals::nodeFlagWord(call, node); },
      [&](std::int32_t node, std::int32_t second) { return nodeBits(call, 1, node, second); });
  f.flush();
}

}  // namespace kamata::v1
