#pragma once
// 0x203BD0: when a car that is going fast, with at least two wheels down, comes near the listener (the node of the car the view follows), it throws
// a burst of sparks backwards from its position, and then waits 30 ticks. The decisions and the burst's origin and direction are
// here; the burst itself is the game's (0x2A2CD8). The roles are assumed. Pure functions of values; the stage that fills them from the
// car and the listeners is stepCarSparkTrigger (spark_trigger_stage.h).
#include <cstdint>

#include "core/vec4.h"

namespace kamata::sim {

inline constexpr std::int32_t kSparkWait = 30;           // ticks between two bursts
inline constexpr std::int32_t kSparkMinWheelsDown = 2;
inline constexpr std::int32_t kSparkBurstDraws = 504;     // the draws of the library's generator a burst takes: 72 sparks of seven (two for the start, five for the launch); particle_test ties it to view::kSparksPerBurst
inline constexpr float kSparkLift = 16.0f;               // an immediate of the instructions: the car's height word times this lifts the origin
inline constexpr std::int32_t kSparkListenerRingShift = 3;  // the listener is near when it is under an eighth of the ring away

// The wait runs down one a tick until it is zero.
inline std::int32_t sparkWaitAfterTick(std::int32_t wait) { return 0 < wait ? wait - 1 : wait; }

inline bool sparkBurstAllowed(std::int32_t wheelsDown, std::int32_t wait, float speed, float speedLimit) {
  return kSparkMinWheelsDown <= wheelsDown && wait == 0 && speedLimit < speed;
}

// The listener is near the car when the signed distance of their nodes round the ring is, in size, under an eighth of the ring.
inline bool sparkListenerNear(std::int32_t nodeDifference, std::int32_t ringSize) {
  const std::int32_t size = nodeDifference < 0 ? static_cast<std::int32_t>(0u - static_cast<std::uint32_t>(nodeDifference)) : nodeDifference;
  return size < (ringSize >> kSparkListenerRingShift);
}

struct SparkBurstArguments {
  core::Vec4 origin, direction;
};

// The burst starts at the car's position raised by its height word times 16, and goes against its velocity.
inline SparkBurstArguments sparkBurstArguments(const core::Vec4& position, const core::Vec4& velocity, float heightWord) {
  SparkBurstArguments out{position, core::scale(velocity, -1.0f)};
  out.origin.y = out.origin.y + heightWord * kSparkLift;
  return out;
}

}  // namespace kamata::sim
