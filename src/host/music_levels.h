#pragma once
// The levels the screens' music's two voices hold (`0x2A1010`): plain numbers, so the load can carry them without the music's own header.
#include <cstdint>

namespace kamata::host {

// The left level of voice 47 and the right level of voice 46 at rest, and what they are worked out from: the given level the voices move to (the options' word scaled, `0x2A1010`), ramp 2's level and the
// stereo word. The voices start at 0 and follow the target by the flush's step (`sim::followedLevel`), so the levels reach `left` and `right` in the third tick after the go (the oracle's 6506, 13012, 13013).
struct MusicLevels {
  std::int16_t left = 0;
  std::int16_t right = 0;
  std::uint16_t target = 0;
  std::uint16_t ramp = 0;
  bool stereo = true;
};

}  // namespace kamata::host
