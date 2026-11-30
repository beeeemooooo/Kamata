#pragma once
// What the line-up table gives a computer-driven car in the races that use it (the duel, Battle Royal and Pac-Man, setup-and-seed.md 6.2): the two limits of its catch-up logic.
#include <cstdint>

namespace kamata::sim {

struct LineUpLimits {
  std::int32_t leading;
  std::int32_t trailing;
};

}  // namespace kamata::sim
