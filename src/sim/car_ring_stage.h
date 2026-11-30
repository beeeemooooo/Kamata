#pragma once
// 0x204520 over the race record and the cars its ring names: once a tick the cars are taken in turn. The original clears three words of every car
// (0x20C840) and sorts the cars by their place along the ring (0x20C890); then, for as many cars as the race has, starting at the car the ring's cursor
// names and going on round the ring, it runs the contacts of the car with the others (0x20D028) and the alignment of the car with the road (0x203A80;
// 0x203A70, which it also calls, is two instructions that return at once and has no stage), scales the car's position by a float of the data section
// into the car's first vector and clears the halfword that allows its particles. The cursor is a local: the original never stores it back.
//
// The callees, in the order they are called, are members of `Callees` (simstate.md 7.3.1); each of them writes the race record or the cars, so the stage
// reads the count and the ring again after each of them (7.3.1 a): `race` is the record the callees write, not a copy. The ref of the car in turn is kept in a
// local across its two callees, as the original keeps it in a saved register.
//   clearRestarts()       0x20C840
//   orderCars()           0x20C890
//   contacts(ref)         0x20D028   for each car of the ring
//   roadAlignment(ref)    0x203A80
// `carAt(ref)` is the lvalue reference to the car a ref names (cars_by_ref.h); it must stay valid across the callees, which the V1 adapter keeps by reading the
// records again in place.
#include <cstddef>
#include <cstdint>
#include <iterator>

#include "core/vec4.h"
#include "sim/car_update.h"
#include "sim/cars_by_ref.h"
#include "sim/race_record.h"

namespace kamata::sim {

// `scale` is the float of the data section the position is scaled by. The ring has room for 14 cars (`Race::ringCars`) and the cursor starts inside it; the
// original reads past the ring otherwise. Ours: the stage stops before it would index past the ring and returns false, and its caller says so (the thunk
// traps: simstate.md 7.4, the callees before it have run and `Call::trap` does not unwind).
template <CarsByRef CarAt, class Callees>
[[nodiscard]] bool stepCarsInTurn(const Race& race, float scale, CarAt&& carAt, Callees&& callees) {
  callees.clearRestarts();
  callees.orderCars();
  if (race.carCount <= 0) return true;
  std::int32_t cursor = race.ringCursor;
  std::int32_t visited = 0;
  do {
    if (cursor < 0 || static_cast<std::size_t>(cursor) >= std::size(race.ringCars)) return false;
    const std::uint32_t ref = race.ringCars[static_cast<std::size_t>(cursor)];
    ++visited;
    ++cursor;
    callees.contacts(ref);
    callees.roadAlignment(ref);
    auto&& car = carAt(ref);
    car.bodyPosition = core::scale(car.carPosition, scale);
    car.particlesAllowed = 0;
    cursor = wrapCursor(cursor, race.carCount);
  } while (visited < race.carCount);
  return true;
}

}  // namespace kamata::sim
