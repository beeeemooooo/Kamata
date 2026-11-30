#pragma once
// The game's bubble sort, which several of its functions repeat (0x20C890, 0x215758, 0x2158D8): `count - 1` passes, each walking from
// the last place down to the pass's own, and swapping a neighbouring pair when the later one `movesUp` past the earlier. A swap needs a
// strict comparison, so the sort is stable. (The original leaves the items of the last swap in work-record words that nothing reads: not kept,
// docs/behaviour/scratch-census.md, register row D33.) Pure function.
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace kamata::sim {

template <class Item, std::size_t Capacity, class MovesUp>
void bubbleSort(std::array<Item, Capacity>& items, std::int32_t count, MovesUp movesUp) {
  for (std::int32_t pass = 0; pass < count - 1; ++pass) {
    for (std::int32_t place = count - 1; pass < place; --place) {
      Item& here = items[static_cast<std::size_t>(place)];
      Item& before = items[static_cast<std::size_t>(place - 1)];
      if (movesUp(here, before)) {
        std::swap(here, before);
      }
    }
  }
}

}  // namespace kamata::sim
