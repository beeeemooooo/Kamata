#include "car_list_view.h"
#include "race_in_flight.h"
#include "sim/car_order_stage.h"

namespace kamata::v1 {

// sim::stepClearRestarts on the race's cars (race_in_flight.h): three words of every car of the list are cleared, [0xE08] (the contacts), [0xE0C]
// (the restart word) and [0xE14] (the impact). The count is the race's (the word at 0x01DBFD14) and the car pointers follow from 0x01DBFD54.
void thunk_20c840(Call& call) {
  RaceListCars race(call);
  if (!race.ok()) return;
  sim::stepClearRestarts(race.race(), [&](std::uint32_t ref) -> CarListView& { return race.carAt(ref); });
  race.flush();
}

}  // namespace kamata::v1
