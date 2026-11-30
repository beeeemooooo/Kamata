#include "car_list_view.h"
#include "race_in_flight.h"
#include "sim/car_order_stage.h"

namespace kamata::v1 {

// sim::stepRankCars on the race's cars (race_in_flight.h; a car's key is its word at +0x1F4) while the game's word at 0x01DC0140 allows it. The ranked
// cars are written as pairs (car, list index) from 0x01DC0AA4, and each car gets its rank in [0xC64] with the previous rank moved to [0xC68].
// The list is checked for the original's room before the game's state word is: a list of more than 14 cars traps even when the word says not to rank (the
// original would do nothing; no fixture and no window has such a list).
void thunk_215758(Call& call) {
  RaceListCars race(call);
  if (!race.ok()) return;
  sim::stepRankCars(race.race(), [&](std::uint32_t ref) -> CarListView& { return race.carAt(ref); });
  race.flush();
}

}  // namespace kamata::v1
