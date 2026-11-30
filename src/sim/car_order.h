#pragma once
// The cars of the race in order, two ways the game sorts them: 0x20C890 by a key assumed to be the car's place along the course,
// ascending, with the place in that order where the gap round the ring between neighbours is widest; 0x215758 by another key (assumed
// a score), descending, which gives each car its rank. Both use the game's bubble sort (bubble_sort.h), which is
// stable. Ported from the instruction order; the roles are assumed. Pure functions of values; where the values live is in
// tests/v1/thunks/thunk_20c890.cpp, thunk_215758.cpp and docs/behaviour/fields-car.md.
#include <cstdint>

#include "sim/bubble_sort.h"
#include "sim/course.h"
#include "sim/race.h"

namespace kamata::sim {

struct CarOrder {
  RaceList order;                // order[k]: the list index of the car in sorted place k
  std::int32_t widestGapAt;     // the sorted place whose gap to the one before is widest; 0 when none
};

// `count` must be at most kMaxRaceCars; `modulus` is the word the original wraps the gaps by (assumed: the course's node count; the keys are nodes of that ring).
inline CarOrder orderCars(const RaceKeys& keys, std::int32_t count, std::int32_t modulus) {
  CarOrder out{};
  out.order = identityList(count);
  bubbleSort(out.order, count, [&](std::int32_t here, std::int32_t before) { return keys[static_cast<std::size_t>(here)] < keys[static_cast<std::size_t>(before)]; });
  std::int32_t widest = 0;
  for (std::int32_t place = 0; place < count - 1; ++place) {
    const std::int32_t gap = ringGapMagnitude(keys[static_cast<std::size_t>(out.order[static_cast<std::size_t>(place)])],
                                              keys[static_cast<std::size_t>(out.order[static_cast<std::size_t>(place + 1)])], modulus);
    if (widest < gap) {
      out.widestGapAt = place + 1;
      widest = gap;
    }
  }
  return out;
}

// 0x215758: the list indices of the cars by descending key (equal keys keep the list's order).
inline RaceList rankCars(const RaceKeys& keys, std::int32_t count) {
  RaceList order = identityList(count);
  bubbleSort(order, count, [&](std::int32_t here, std::int32_t before) {
    return keys[static_cast<std::size_t>(before)] < keys[static_cast<std::size_t>(here)];
  });
  return order;
}

}  // namespace kamata::sim
