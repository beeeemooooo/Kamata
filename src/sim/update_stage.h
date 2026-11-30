#pragma once
// The update of one tick, 0x2045E8 (docs/behaviour/simstate.md 7.3.1, 8.5): the root of the tree. It calls the functions of the tree in the order of
// the original and decides nothing but which cars they are called on and whether the player step runs; each function is a member of `Callees`,
// named after what it does, in the order it is called. The lists of cars hold refs (simstate.md 3.4) which the stage passes on unresolved: a callee
// knows what a ref names (a guest pointer in V1, an index plus one in `sim::step`).
//
// Rules the original follows and the stage keeps (simstate.md 7.3.1 a): the counts, the mode and every list entry are read from `race` again
// after each callee, because a callee may write them; `race` is a reference to the record the callees write, not a copy.
#include <cstdint>
#include <iterator>

#include "sim/car_update.h"
#include "sim/race_record.h"

namespace kamata::sim {

// The members of `Callees`, in the order they are called (the originals' addresses are the comments):
//   neighboursOfAllCars()            0x215BD8   once, first
//   for each player car of the first list (the count `race.playerCount`; index i):
//     playerStep(car, i)             0x211778   only while the game's mode word is not negative (`playerStepRuns`)
//     carUpdate(car)                 0x204488
//     playerSound(i)                 0x216CC8
//     rumble(car, i)                 0x204018   the first entry: the car's rumble on its player's pad
//   for each car of the second list (`race.computerCount`; index i):
//     computerCarUpdate(car)         0x207268
//     excursionMark(i)               0x217420
//   carsInTurn()                     0x204520
//   rankCars()                       0x215758
//   statusSlots()                    0x2289F8   the original jumps to it: nothing follows
// A list has the room of the hub's (`Race::playerList`, `Race::computerList`). The original indexes past it into whatever follows in memory (the
// player list runs into the computer list); ours: the stage stops before the first callee that would index past the list and returns false, and
// its caller says so (the thunk traps: simstate.md 7.4, the callees before it have run and `Call::trap` does not unwind). The callee object must
// hold the very object `race` refers to, not a copy: its calls write that record and the stage reads it again.
template <class Callees>
[[nodiscard]] bool stepUpdate(const Race& race, Callees&& callees) {
  callees.neighboursOfAllCars();
  for (std::int32_t index = 0; index < race.playerCount; ++index) {
    const std::uint32_t at = static_cast<std::uint32_t>(index);
    if (at >= std::size(race.playerList)) return false;
    if (playerStepRuns(race.gameMode)) callees.playerStep(race.playerList[at], at);
    callees.carUpdate(race.playerList[at]);
    callees.playerSound(at);
    callees.rumble(race.playerList[at], at);
  }
  for (std::int32_t index = 0; index < race.computerCount; ++index) {
    const std::uint32_t at = static_cast<std::uint32_t>(index);
    if (at >= std::size(race.computerList)) return false;
    callees.computerCarUpdate(race.computerList[at]);
    callees.excursionMark(at);
  }
  callees.carsInTurn();
  callees.rankCars();
  callees.statusSlots();
  return true;
}

}  // namespace kamata::sim
