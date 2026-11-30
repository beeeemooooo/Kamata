#pragma once
// The game's string copy (`0x2D6730`, strcpy): the bytes up to and including the terminator; the rest of the destination is left as it was, so a shorter string over a longer one keeps the old tail.
// The record's tables of names (the 99 trial's and the Time Attack's) move and write names with it.
#include <cstddef>
#include <cstdint>

namespace kamata::career {

template <class Destination, class Source>
void copy_game_string(Destination& destination, const Source& source) {
  for (std::size_t i = 0; i < destination.size() && i < source.size(); ++i) {
    destination[i] = static_cast<std::uint8_t>(source[i]);
    if (source[i] == 0) break;
  }
}

}  // namespace kamata::career
