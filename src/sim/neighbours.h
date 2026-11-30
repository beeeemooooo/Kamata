#pragma once
// 0x2158D8: the cars nearest a car along the course. Each other car's key (the same kind of key that ranks them, assumed a progress
// along the course) less the car's own, taken modulo the course's size and wrapped to the short way round, gives a signed gap; the others are sorted by the size of the gap
// (the game's bubble sort, bubble_sort.h) and the nearest seven with a gap that is not negative fill one list of the car (with their
// gaps, the others of the list left at the half size) and the nearest seven with a negative gap another (left at minus the half
// size). Cars are named by their index in the race's list; neighbours_stage.h turns them into refs. Ported from the instruction order; the
// roles are assumed. Pure function of values; where the values live is neighbours_stage.h and the maps
// of tests/v1/thunks (race_map.h, car_neighbour_view.h).
#include <array>
#include <cstdint>

#include "sim/bubble_sort.h"
#include "sim/course.h"
#include "sim/race.h"

namespace kamata::sim {

inline constexpr std::int32_t kNeighbourSlots = 7;
inline constexpr std::int32_t kNoCar = -1;

struct NeighbourEntry {
  std::int32_t car;       // the list index
  std::int32_t gap;       // signed, the short way round
  std::int32_t distance;  // the size of the gap
};

struct NeighbourList {
  std::array<std::int32_t, kNeighbourSlots> cars;
  std::array<std::int32_t, kNeighbourSlots> gaps;
};

struct Neighbours {
  NeighbourList ahead;         // gaps not negative
  NeighbourList behind;        // gaps negative
};

// `self` is the list index of the car, which must be in the list once; `modulus` must be positive (the original traps on zero) and
// `count` at most kMaxRaceCars.
inline Neighbours findNeighbours(const RaceKeys& keys, std::int32_t count, std::int32_t self, std::int32_t modulus) {
  Neighbours out{};
  const std::int32_t half = modulus / 2;
  std::array<NeighbourEntry, kMaxRaceCars> entries{};  // the others, sorted by distance
  std::int32_t entryCount = 0;
  for (std::int32_t i = 0; i < count; ++i) {
    if (i == self) continue;
    const std::int32_t difference = static_cast<std::int32_t>(static_cast<std::uint32_t>(keys[static_cast<std::size_t>(i)]) -
                                                              static_cast<std::uint32_t>(keys[static_cast<std::size_t>(self)]));
    const std::int32_t gap = shortWayRound(difference % modulus, modulus);
    entries[static_cast<std::size_t>(entryCount++)] = {i, gap, gap < 0 ? static_cast<std::int32_t>(0u - static_cast<std::uint32_t>(gap)) : gap};
  }
  bubbleSort(entries, count - 1, [](const NeighbourEntry& here, const NeighbourEntry& before) { return here.distance < before.distance; });
  out.ahead.cars.fill(kNoCar);
  out.ahead.gaps.fill(half);
  out.behind.cars.fill(kNoCar);
  out.behind.gaps.fill(-half);
  std::int32_t aheadCount = 0, behindCount = 0;
  for (std::int32_t i = 0; i < count - 1; ++i) {
    const NeighbourEntry& entry = entries[static_cast<std::size_t>(i)];
    NeighbourList& list = entry.gap < 0 ? out.behind : out.ahead;
    std::int32_t& used = entry.gap < 0 ? behindCount : aheadCount;
    if (used >= kNeighbourSlots) continue;
    list.cars[static_cast<std::size_t>(used)] = entry.car;
    list.gaps[static_cast<std::size_t>(used)] = entry.gap;
    ++used;
  }
  return out;
}

}  // namespace kamata::sim
