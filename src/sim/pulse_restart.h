#pragma once
// 0x205FE8: the end of the lane planning of a computer driver, once a tick. After the planners have run (the avoidance, the cars that
// would reach this one, the gaps, the chase and the rest) the driver has no target when nothing holds it any more (no flag set, and
// both its remaining times at zero or under); it then starts the next one, either from the planners' own set-up (when the pulse mode is
// not zero) or from two draws of the game's random fraction: a target across the course and the time to hold it. The roles are
// assumed. Pure functions of values; where the values live is in tests/v1/thunks/thunk_205fe8.cpp and docs/behaviour/fields-car.md.
#include <cstdint>

#include "sim/random.h"

namespace kamata::sim {

inline constexpr float kPulseDrawCentre = 0.5f;  // an immediate of the instructions: the draw is taken from its middle
inline constexpr float kPulseFull = 1.0f;        // an immediate of the instructions: two of the driver's words start at one
inline constexpr float kPulseHoldBase = 1.0f;    // and the time to hold the target is one more than the second draw

enum class PulseRestartKind { None, FromSetup, FromDraws };

// `mode` is the pulse's mode word: the planners' set-up is used when it is not zero.
inline PulseRestartKind pulseRestartKind(std::int32_t holdFlag, float remainingFirst, float remainingSecond, std::int32_t mode) {
  if (holdFlag != 0 || !(remainingFirst <= 0.0f) || !(remainingSecond <= 0.0f)) return PulseRestartKind::None;
  return mode != 0 ? PulseRestartKind::FromSetup : PulseRestartKind::FromDraws;
}

struct PulseRestartTarget {
  std::uint32_t randomState;  // the game's random state after the two draws
  float target;               // across the course
  float offset;               // the target less where the driver is across it
  float hold;                 // the time to hold it
};

// Two draws of the random fraction: the first taken about its middle and scaled is the target, the second plus one the time to hold it.
inline PulseRestartTarget pulseRestartFromDraws(std::uint32_t randomState, float divisor, float scale, float across) {
  const RandomFractionStep first = nextRandomFraction(randomState, divisor);
  const RandomFractionStep second = nextRandomFraction(first.state, divisor);
  const float target = (first.fraction - kPulseDrawCentre) * scale;
  return {second.state, target, target - across, second.fraction + kPulseHoldBase};
}

}  // namespace kamata::sim
