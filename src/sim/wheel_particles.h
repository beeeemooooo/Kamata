#pragma once
// 0x203CF8: which wheels of a car ask for a wheel particle (particle.h) this tick, in the order the original asks. A fast car asks for
// every wheel whose contact word is exactly 1 and whose limit word is set; then a car of the plain variant (zero) in the
// pulse mode 1 above a second speed asks for its rear wheels whose limit word is set. A wheel can ask twice, and the order matters
// because every particle draws from the game's random state. Ported from the instruction order; the roles are assumed. Pure function
// of values; the stage that fills it from the car is stepCarWheelParticles (wheel_particle_stage.h).
#include <array>
#include <cstdint>

#include "sim/wheel.h"

namespace kamata::sim {

struct WheelParticleAsks {
  std::array<std::int32_t, 2 * kWheelCount> wheels;  // the wheel indices, in the order of the asks
  std::int32_t count;
};

struct WheelParticleAskInputs {
  float speed;
  float firstSpeedFloor;   // the speed under which no wheel asks in the first round
  float secondSpeedFloor;  // ... and in the second
  std::array<std::int32_t, kWheelCount> contact;   // the wheels' contact words
  std::array<std::int32_t, kWheelCount> atLimit;   // the wheels' limit words
  std::int32_t variant;     // the car's variant (0: the plain one)
  std::int32_t pulseMode;   // the car's pulse mode
};

inline WheelParticleAsks askWheelParticles(const WheelParticleAskInputs& in) {
  WheelParticleAsks out{};
  if (in.firstSpeedFloor < in.speed)
    for (std::int32_t wheel = 0; wheel < kWheelCount; ++wheel)
      if (in.contact[static_cast<std::size_t>(wheel)] == 1 && in.atLimit[static_cast<std::size_t>(wheel)] != 0)
        out.wheels[static_cast<std::size_t>(out.count++)] = wheel;
  if (in.variant == 0 && in.pulseMode == 1 && in.secondSpeedFloor < in.speed)
    for (std::int32_t wheel = kFirstRearWheel; wheel < kWheelCount; ++wheel)
      if (in.atLimit[static_cast<std::size_t>(wheel)] != 0) out.wheels[static_cast<std::size_t>(out.count++)] = wheel;
  return out;
}

}  // namespace kamata::sim
