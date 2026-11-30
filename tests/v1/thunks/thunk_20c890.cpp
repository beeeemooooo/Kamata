#include "car_list_view.h"
#include "course_globals.h"
#include "race_in_flight.h"
#include "sim/car_order_stage.h"

namespace kamata::v1 {

// sim::stepOrderCars on the race's cars (race_in_flight.h; a car's key is its word at +0x1F0). The sorted list is the race's ring of cars
// (0x01DC0B84) and the place of the widest gap its cursor (0x01DC0BBC). The original also copies the list into the work record at +0x838 and the
// car the last swap moved to +0x870: words nothing reads, which the port does not write (uncompared_scratch.h: the lockstep leaves them out). The word the gaps wrap by (assumed the ring's node count) is the global at
// gp - 0x5934. The original ends by jumping to the cache flush (0x2DC640), which has no counterpart.
void thunk_20c890(Call& call) {
  RaceListCars race(call);
  if (!race.ok()) return;
  sim::stepOrderCars(race.race(), call.readS32(call.globalPointer() - globals::kKeyRingFromGp),
                     [&](std::uint32_t ref) -> CarListView& { return race.carAt(ref); });
  race.flush();
}

}  // namespace kamata::v1
