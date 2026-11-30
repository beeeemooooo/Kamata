#pragma once
// The functions of the update that go over the cars of the race as a list (0x20C840, 0x20C890, 0x215758), as stages over the race record
// (race_record.h: the count, the list of cars, the places they are written to) and the cars the list names. The arithmetic is car_order.h.
//
// A stage reaches a car through `carAt(ref)`, which gives the car the list entry `ref` names; a stage never counts on how a ref is made (a guest address
// in V1, an index plus one in `sim::step`, simstate.md 3.4) and writes refs only by copying them. What a stage asks of the object `carAt` gives is a
// few members, which `Car` has and the narrow view of the V1 thunks (tests/v1/thunks/car_list_view.h) has too, so that a car of the real record and
// the few words of a car the V0 harness lays out 0x20 bytes apart are the same to the stage (simstate.md 7.3.2).
//
// Preconditions: the race has at most `kMaxRaceCars` cars (the original's arrays hold no more; the V1 thunk traps on more before it stores anything, and
// the loader will check it, simstate.md 8.4), and every ref of the first `carCount` entries of the list names a car.
#include <cstddef>
#include <cstdint>

#include "sim/car_order.h"
#include "sim/cars_by_ref.h"
#include "sim/race.h"
#include "sim/race_record.h"

namespace kamata::sim {

// What a stage asks of `carAt` (cars_by_ref.h): the car has the members of the stage that uses it (`restart`, `contacts`, `impact` for 0x20C840;
// `keyByRing` for 0x20C890; `trackKey`, `rank`, `previousRank` for 0x215758), of the types `Car` has.

// 0x20C840: three words of every car of the race are cleared: the bits of its contacts, the word the original calls the restart (+0xE0C, which
// 0x20D028 treats as the bit of the car touched last) and its biggest impact level.
template <CarsByRef CarAt>
void stepClearRestarts(const Race& race, CarAt&& carAt) {
  for (std::int32_t i = 0; i < race.carCount; ++i) {
    auto&& car = carAt(race.allCars[static_cast<std::size_t>(i)]);
    car.impact = 0;
    car.contacts = 0;
    car.restart = 0;
  }
}

// 0x20C890: the cars sorted by the key brought into the ring (`keyByRing`), ascending, into the race's ring of cars (`ringCars`), the place whose gap
// to the one before is widest as the ring's cursor. (The original also copies the order and the car of the last swap into the work record, where nothing
// reads them: not kept, register row D33.) `modulus` is the ring the gaps wrap by (the global the original reads).
template <CarsByRef CarAt>
void stepOrderCars(Race& race, std::int32_t modulus, CarAt&& carAt) {
  RaceKeys keys{};
  for (std::int32_t i = 0; i < race.carCount; ++i) keys[static_cast<std::size_t>(i)] = static_cast<std::int32_t>(carAt(race.allCars[static_cast<std::size_t>(i)]).keyByRing);
  const CarOrder out = orderCars(keys, race.carCount, modulus);
  for (std::int32_t place = 0; place < race.carCount; ++place) {
    race.ringCars[static_cast<std::size_t>(place)] = race.allCars[static_cast<std::size_t>(out.order[static_cast<std::size_t>(place)])];
  }
  race.ringCursor = out.widestGapAt;
}

// 0x215758: while the game's state word allows it, the cars ranked by the key along the course (`trackKey`), descending: the race's pairs (car, list
// index) in rank order, and in each car its rank, the previous one moved to `previousRank`.
template <CarsByRef CarAt>
void stepRankCars(Race& race, CarAt&& carAt) {
  if (!ranksInGameState(race.gameMode)) return;
  RaceKeys keys{};
  for (std::int32_t i = 0; i < race.carCount; ++i) keys[static_cast<std::size_t>(i)] = static_cast<std::int32_t>(carAt(race.allCars[static_cast<std::size_t>(i)]).trackKey);
  const RaceList order = rankCars(keys, race.carCount);
  for (std::int32_t rank = 0; rank < race.carCount; ++rank) {
    const std::int32_t listIndex = order[static_cast<std::size_t>(rank)];
    race.rankedPairs[2 * static_cast<std::size_t>(rank)] = race.allCars[static_cast<std::size_t>(listIndex)];
    race.rankedPairs[2 * static_cast<std::size_t>(rank) + 1] = static_cast<std::uint32_t>(listIndex);
  }
  for (std::int32_t rank = 0; rank < race.carCount; ++rank) {
    auto&& car = carAt(race.allCars[static_cast<std::size_t>(order[static_cast<std::size_t>(rank)])]);
    car.previousRank = car.rank;
    car.rank = static_cast<std::uint32_t>(rank);
  }
}

}  // namespace kamata::sim
