#pragma once
// 0x206B78: a computer-driven car lifts the throttle when its revs pass a random upper limit and applies it again when they fall
// below a random lower one: the throttle bits of its pad word (pad_word.h) are cleared or set and the limit moves to a new random
// value near the other end of the engine's range. The role is assumed from the arithmetic; the names say what each value does in
// it. A pure function of values; the random state is part of the state; where the values live is in
// tests/v1/thunks/thunk_206b78.cpp and docs/behaviour/fields-car.md.
#include <cstdint>

#include "sim/pad_word.h"
#include "sim/race.h"
#include "sim/random.h"

namespace kamata::sim {

// The two floats of the car's engine data the band reads.
struct EngineBand {
  float redline;
  float downshiftRevs;
};

struct RevBandState {
  std::uint32_t padWord;
  float threshold;          // the revs at which the throttle changes next
  std::uint32_t randomState;
};

struct RevBandInputs {
  std::int32_t carClass;    // the car's class; the logic is for classes below 12
  std::int32_t gameMode;    // and for game modes below 2 (mode 1 also applies the throttle late in its timer)
  std::int32_t timer;       // the game's frame counter
  float revs;
  float redline;            // engine data
  float downshiftRevs;      // engine data (gearbox.h's downshiftRevs): the lower end of the lift-off band
  float fractionDivisor;    // the game's constant for a random fraction
};

namespace rev_band_detail {
constexpr std::int32_t kLateTimer = 0x168;
constexpr float kBelowRedline = 500.0f;   // the upper limit is this far below the redline, minus up to this much
constexpr float kAboveLower = 1000.0f;    // the lower limit is the engine's lower revs plus up to this much
}  // namespace rev_band_detail

inline RevBandState updateRevBand(RevBandState s, const RevBandInputs& in) {
  using namespace rev_band_detail;
  if (!(in.carClass < kRegularClassLimit) || !(in.gameMode < 2)) return s;
  if (throttleLevel(s.padWord) == 0) {
    if (in.revs < s.threshold) {
      s.padWord = s.padWord | kThrottleBits;
      const RandomFractionStep draw = nextRandomFraction(s.randomState, in.fractionDivisor);
      s.randomState = draw.state;
      s.threshold = (in.redline - kBelowRedline) - draw.fraction * kBelowRedline;
    }
  } else if (s.threshold < in.revs) {
    s.padWord = s.padWord & ~kThrottleBits;
    const RandomFractionStep draw = nextRandomFraction(s.randomState, in.fractionDivisor);
    s.randomState = draw.state;
    s.threshold = in.downshiftRevs + draw.fraction * kAboveLower;
  }
  if (in.gameMode == 1 && !(in.timer < kLateTimer)) s.padWord = s.padWord | kThrottleBits;
  return s;
}

}  // namespace kamata::sim
