#include "car_neighbour_view.h"
#include "course_globals.h"
#include "sim/neighbours_stage.h"

namespace kamata::v1 {

// sim::stepFindNeighbours for the car in a0 on the race's cars (race_in_flight.h; the keys are read from the cars, +0x1F4 of each, the lists written through a view). The original also leaves, in the
// work record the global at gp - 0x5928 points at, the sorted entries from +0xAA0 (twelve bytes each) and the entry the last swap moved up at +0xB3C: words
// nothing reads, which the port does not write (uncompared_scratch.h); in the car: [0xD98] the cars ahead, [0xDB4] their gaps, [0xDD0] the cars behind, [0xDEC] their gaps (seven each). The word the gaps
// wrap by (assumed the ring's node count) is the global at gp - 0x5934. The original traps on a zero modulus; a car that is not in the list exactly once is
// not a case it was written for: both trap here before anything is stored.
void thunk_2158d8(Call& call) {
  RaceNeighbourCars race(call);
  if (!race.ok()) return;
  const std::int32_t modulus = call.readS32(call.globalPointer() - globals::kKeyRingFromGp);
  std::int32_t matches = 0;
  for (std::int32_t i = 0; i < race.race().carCount; ++i) matches += race.race().allCars[static_cast<std::size_t>(i)] == call.argument(0) ? 1 : 0;
  if (!sim::neighboursApply(race.race(), modulus) || matches != 1) {
    call.trap("no neighbours without a positive modulus, with a car in the list twice, or for a car that is not in it");
    return;
  }
  const auto keyOf = [&](std::uint32_t ref) { return carKey(call, ref); };
  const auto listsOf = [&](std::uint32_t ref) -> CarNeighbourView& { return race.carAt(ref); };
  sim::stepFindNeighbours(race.race(), call.argument(0), modulus, keyOf, listsOf);
  race.flush();
}

}  // namespace kamata::v1
