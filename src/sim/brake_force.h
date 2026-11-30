#pragma once
// 0x211268: a ramped input like input_ramp.h and, while a flag is set, a force from it. The role is assumed from the arithmetic
// (a pedal level 0 to 7 in bits 11 to 13 of the pad word); the names say what each value does in the arithmetic, not what the
// game calls it. A pure function of values; the stage that fills it from the car is stepCarBrakeForce (pedal_stage.h).
#include <cstdint>

#include "sim/pad_word.h"
#include "sim/ramp.h"

namespace kamata::sim {

struct BrakeForceState {
  float ramp;   // kept between ticks
  float total;  // the accumulator the force is added to
};

// Values the original reads from its data.
struct BrakeForceConstants {
  float riseDivisor;  // the ramp rises by dt / riseDivisor
  float threshold;    // a signal below this counts as 0
  float scale;
};

// The values of one tick.
struct BrakeForceInputs {
  std::uint16_t pad;
  bool active;    // the flag that enables the force
  float signal;   // its magnitude, limited to 1
  float gain;     // gain * scale * limited signal * ramp is the force
  float reverse;  // the force changes sign when this is above zero
};

struct BrakeForceResult {
  float target;  // level / 7
  bool active;   // force is meaningful, and the total changed, only when set; the original stores nothing otherwise
  float force;
  BrakeForceState state;
};

inline BrakeForceResult updateBrakeForce(BrakeForceState state, float dt, const BrakeForceConstants& p, const BrakeForceInputs& in) {
  const float target = static_cast<float>(brakeLevel(in.pad)) / static_cast<float>(kMaxLevel);
  state.ramp = (in.pad & kBrakeBits) != 0 ? risenRamp(state.ramp, dt, p.riseDivisor, target) : 0.0f;
  if (!in.active) return {target, false, 0.0f, state};
  float magnitude = in.signal < 0.0f ? -in.signal : in.signal;
  if (1.0f < magnitude)
    magnitude = 1.0f;
  else if (magnitude < p.threshold)
    magnitude = 0.0f;
  float force = ((in.gain * p.scale) * magnitude) * state.ramp;
  if (0.0f < in.reverse) force = -force;
  state.total = state.total + force;
  return {target, true, force, state};
}

}  // namespace kamata::sim
