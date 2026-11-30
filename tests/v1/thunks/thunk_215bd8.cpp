#include "car_neighbour_view.h"
#include "course_globals.h"
#include "sim/neighbours_stage.h"

namespace kamata::v1 {

// sim::stepAllNeighbours: the neighbours of every car of the race, in the list's order (thunk_2158d8.cpp has the records and the traps; here every car must be
// in the list once, and the check is made for all of them before anything is stored).
void thunk_215bd8(Call& call) {
  RaceNeighbourCars race(call);
  if (!race.ok()) return;
  const std::int32_t modulus = call.readS32(call.globalPointer() - globals::kKeyRingFromGp);
  if (!sim::neighboursApply(race.race(), modulus)) {
    call.trap("no neighbours without a positive modulus or with a car in the list twice");
    return;
  }
  const auto keyOf = [&](std::uint32_t ref) { return carKey(call, ref); };
  const auto listsOf = [&](std::uint32_t ref) -> CarNeighbourView& { return race.carAt(ref); };
  sim::stepAllNeighbours(race.race(), modulus, keyOf, listsOf);
  race.flush();
}

}  // namespace kamata::v1
