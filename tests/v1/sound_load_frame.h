#pragma once
// The frame the original's sound loader started at, found from a recording: the loader seeds the C library's generator with the frame counter plus one (0x2998D0, state 0),
// and the generator at the race's first call is that many draws on. The oracle's first call holds the generator and the counter at the race's start, so the frame is the one
// that seeds a few draws back to the first call's state. In every recording the first call is 120 frames after the load starts and 18 draws after its seed (the loader's eight
// and ten more of the race's start, which this program does not make: K4 Q3), in the demo's mode 11 (the loader makes none there). Test layer.
#include <cstdint>

#include "core/library_random.h"

namespace kamata::v1 {

inline std::uint32_t advanceLibrary(std::uint32_t state, unsigned draws) {
  for (unsigned i = 0; i < draws; ++i) state = core::nextLinearState(state);
  return state;
}

// The frame `frame` and the number of draws `draws` after the seed `frame + 1` that make `state`, the fewest draws first, over the frames up to `frameWord`.
inline bool findLoadFrame(std::uint32_t state, std::uint32_t frameWord, std::uint32_t& frame, unsigned& draws) {
  for (unsigned k = 0; k <= 40; ++k) {
    for (std::uint32_t f = frameWord;; --f) {
      if (advanceLibrary(f + 1, k) == state) {
        frame = f;
        draws = k;
        return true;
      }
      if (f == 0) break;
    }
  }
  return false;
}

}  // namespace kamata::v1
