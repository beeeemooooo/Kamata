#include "car_io.h"
#include "driver_globals.h"
#include "player_status_map.h"

namespace kamata::v1 {

// sim::stepCarCatchUp on the car in a0 (the field map: car_map.h; the game's words, the leader's score and the table of the players' status:
// driver_globals.h). The flag goes to the player's status record (player_status_map.h).
void thunk_205e90(Call& call) {
  CarInFlight f(call, call.argument(0));
  sim::stepCarCatchUp(
      f.car(), f.body(), globals::catchUpGlobals(call), [&](std::uint32_t other) { return globals::carScore(call, other); },
      [&](std::uint32_t player, bool flagged) {
        PlayerStatusInFlight status = statusOf(call, player, call.argument(0));
        status.record().catchUp = flagged ? 1 : 0;
        status.flush();
      });
  f.flush();
}

}  // namespace kamata::v1
