#include "car_io.h"
#include "course_globals.h"
#include "player_globals.h"
#include "player_status_map.h"
#include "sim/player_status_stage.h"
#include "thunk.h"

namespace kamata::v1 {

// sim::stepCarPlayerFlags on the car in a0 (the field map: car_map.h) and the status record of its player (player_status_map.h). Globals: the
// game's state word (course_globals.h) and the two thresholds (player_globals.h).
void thunk_203df0(Call& call) {
  const std::uint32_t car = call.argument(0);
  CarInFlight f(call, car);
  PlayerStatusInFlight status = statusOf(call, f.body().player, car);
  sim::stepCarPlayerFlags(f.car(), status.record(), call.readS32(globals::kGameState), globals::playerFlagsSetup(call));
  f.flush();
  status.flush();
}

}  // namespace kamata::v1
