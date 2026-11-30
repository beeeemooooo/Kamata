#pragma once
// The game's random numbers (0x211AA0, 0x211BD0, 0x211C10): a linear congruential generator on 32 bits whose top 16 bits are the
// value, one state for the game and one per car. (The C library's rand, 0x2D5F40, is the same recurrence on a state of its own: core/library_random.h.)
// A pure function of the state; where the states live is in the thunks and docs/behaviour/fields-car.md and fields-spark.md.
#include <cstdint>

#include "core/library_random.h"

namespace kamata::sim {

struct RandomStep {
  std::uint32_t state;  // the new state
  std::uint32_t value;  // the value drawn: 0 to 65535: the top 16 bits
};

inline std::uint32_t nextRandomState(std::uint32_t state) { return core::nextLinearState(state); }

inline RandomStep nextRandom(std::uint32_t state) {
  const std::uint32_t next = nextRandomState(state);
  return {next, next >> 16};
}

struct RandomFractionStep {
  std::uint32_t state;
  float fraction;
};

// 0x211C10: the next value of the generator as a fraction.
inline RandomFractionStep nextRandomFraction(std::uint32_t state, float divisor) {
  const RandomStep step = nextRandom(state);
  return {step.state, core::randomFraction(step.value, divisor)};
}

// A run of draws from one state, for a kernel that draws several in a row: each call is its own statement, so the order is the
// order of the calls. The state to store back is `state`.
struct RandomStream {
  std::uint32_t state;
  float divisor;  // the game's constant for fractions (65536)

  std::uint32_t value() {
    const RandomStep step = nextRandom(state);
    state = step.state;
    return step.value;
  }
  float fraction() { return core::randomFraction(value(), divisor); }
};

}  // namespace kamata::sim
