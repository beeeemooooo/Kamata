#pragma once
// 0x211178: an input that is smoothed over time and squared (the role is assumed: a pedal-like input). A pure function of
// values; the stage that fills it from the car is stepCarThrottle (pedal_stage.h).
#include <cstdint>

#include "sim/pad_word.h"
#include "sim/ramp.h"

namespace kamata::sim {

// What the function keeps between ticks.
struct InputRampState {
  float ramp;
  float output;
};
struct InputRampResult {
  float target;  // the throttle level of the pad word (pad_word.h) over its largest value
  InputRampState state;
};

// While the level is not zero, `ramp` rises by dt / riseDivisor and is held at the target; the output is the ramp, or 0 in
// mode 1. With the level zero: in mode 2 the output rises by dt / fallDivisor to at most 1 and the ramp stays; in any other
// mode both clear. The output is then squared. A zero divisor gives Inf, as plain float does.
inline InputRampResult updateInputRamp(InputRampState in, std::uint16_t pad, std::int32_t mode, float dt, float riseDivisor,
                                       float fallDivisor) {
  InputRampResult r{static_cast<float>(throttleLevel(pad)) / static_cast<float>(kMaxLevel), in};
  if ((pad & kThrottleBits) == 0) {
    if (mode == 2) {
      const float next = in.output + dt / fallDivisor;
      r.state.output = 1.0f < next ? 1.0f : next;
    } else {
      r.state = {0.0f, 0.0f};
    }
  } else {
    r.state.ramp = risenRamp(in.ramp, dt, riseDivisor, r.target);
    r.state.output = mode == 1 ? 0.0f : r.state.ramp;
  }
  r.state.output = r.state.output * r.state.output;
  return r;
}

}  // namespace kamata::sim
