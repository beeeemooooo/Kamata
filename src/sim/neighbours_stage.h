#pragma once
// 0x2158D8 and 0x215BD8: the cars nearest each car along the course, as stages over the race record (race_record.h), the work record (the sorted entries are
// left there) and the cars the race's list names. A stage reads the key along the course of every car of the list through `keyOf(ref)`, a lookup that
// gives the value (simstate.md 7.3.2), and reaches the car it makes the lists for through `listsOf(ref)`, which gives an lvalue reference to an object with
// `carsAhead`, `aheadGaps`, `carsBehind` and `behindGaps` of the types `Car` has (`Car` itself in `sim::step` once it is built, the narrow view of the V1 thunks in
// tests/v1/thunks/car_neighbour_view.h). Two callables because the cars of the list are many and only the lists of one (or each, in turn) are written: a
// view of the lists of every car the keys are read from would overlap in the V0 harness, where the cars are a few words apart. The arithmetic is neighbours.h. The stage stores none of the members it reads through `keyOf` (`trackKey`), which the V1
// aliasing guard cannot see (simstate.md 7.5).
//
// Preconditions (`neighboursApply` says them in one place; the V1 thunks trap on them before they store anything and the loader will check them, simstate.md
// 8.4): at most `kMaxRaceCars` cars, a positive `modulus` (the original breaks on zero) and every car named once in the race's list; the car the lists are made
// for is one of them (without that, the sorted entries would not fit the room the work record has for them).
#include <cstddef>
#include <cstdint>

#include "sim/cars_by_ref.h"
#include "sim/neighbours.h"
#include "sim/race_record.h"

namespace kamata::sim {

// Whether each of the first `carCount` entries of the race's list names a different car (a car in the list twice is not a case the original was written for).
inline bool carsListedOnce(const Race& race) { return refsDistinct(race.allCars, race.carCount); }

// Whether the stages below may run: no cars, or a positive modulus and each car of the list named once (the original breaks on a modulus of zero; a negative one,
// or a car named twice, is not a case it was written for).
inline bool neighboursApply(const Race& race, std::int32_t modulus) { return race.carCount == 0 || (modulus > 0 && carsListedOnce(race)); }

// 0x2158D8. `self` is the ref of the car the lists are made for: the car's two lists get the nearest seven cars ahead of it and behind it with their
// gaps, the unused places of the lists left at no car and at plus and minus half the modulus. (The sorted entries the original leaves in the work record
// are read by nothing: not kept, register row D33.)
template <KeyByRef KeyOf, CarsByRef ListsOf>
void stepFindNeighbours(const Race& race, std::uint32_t self, std::int32_t modulus, KeyOf&& keyOf, ListsOf&& listsOf) {
  RaceKeys keys{};
  std::int32_t selfIndex = kNoCar;
  for (std::int32_t i = 0; i < race.carCount; ++i) {
    const std::uint32_t ref = race.allCars[static_cast<std::size_t>(i)];
    keys[static_cast<std::size_t>(i)] = static_cast<std::int32_t>(keyOf(ref));
    if (ref == self) selfIndex = i;
  }
  const Neighbours out = findNeighbours(keys, race.carCount, selfIndex, modulus);
  const auto refOf = [&](std::int32_t index) { return index == kNoCar ? 0u : race.allCars[static_cast<std::size_t>(index)]; };
  auto&& car = listsOf(self);
  for (std::size_t k = 0; k < static_cast<std::size_t>(kNeighbourSlots); ++k) {
    car.carsAhead[k] = refOf(out.ahead.cars[k]);
    car.aheadGaps[k] = out.ahead.gaps[k];
    car.carsBehind[k] = refOf(out.behind.cars[k]);
    car.behindGaps[k] = out.behind.gaps[k];
  }
}

// 0x215BD8: the neighbours of every car of the race, in the list's order.
template <KeyByRef KeyOf, CarsByRef ListsOf>
void stepAllNeighbours(const Race& race, std::int32_t modulus, KeyOf&& keyOf, ListsOf&& listsOf) {
  for (std::int32_t i = 0; i < race.carCount; ++i) stepFindNeighbours(race, race.allCars[static_cast<std::size_t>(i)], modulus, keyOf, listsOf);
}

}  // namespace kamata::sim
