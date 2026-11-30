#pragma once
// The step the pedal-like inputs share (0x211178, 0x211268): a ramp rises by dt / divisor and is held at a target.

namespace kamata::sim {

inline float risenRamp(float ramp, float dt, float divisor, float target) {
  const float next = ramp + dt / divisor;
  return target < next ? target : next;
}

}  // namespace kamata::sim
