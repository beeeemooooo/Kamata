#pragma once
// 0x206EC0 (the part that is not a call of the planners): the engine's output torque takes the clutch's torque when the wheels are driven,
// and, while a time remains (a launch assist, assumed), a share more that depends on how far the time is of a limit the car's tuning
// record gives: a straight share up to 60, over it the square of the ratio. The time then runs down. At the end the driver's level starts
// at one when it is at zero, a count of the game is two or more (players, assumed) and a word of the car is zero. The roles are assumed.
// Pure functions of values; where the values live is in src/sim/drivetrain_stage.h and docs/behaviour/fields-car.md.
#include <cstdint>

namespace kamata::sim {

inline constexpr float kClutchLimitStraight = 60.0f;  // an immediate of the instructions
inline constexpr std::int32_t kLevelStartCount = 2;
inline constexpr float kLevelStarted = 1.0f;

// The launch assist runs while the time that remains is over zero.
inline bool launchAssistActive(float remaining) { return 0.0f < remaining; }

struct ClutchLoadInputs {
  bool driven;
  float torque;                        // the engine's output so far
  float clutchTorque;
  float remaining;                     // the time that remains
  float limit, share;                  // from the tuning record (only read while the assist is active)
  float timeStep;
  float straightScale, straightDivisor;  // the straight share is remaining / limit * share * scale / divisor
  float squaredScale, squaredDivisor;    // the other is (remaining / limit)^2 * share * scale / divisor
};

struct ClutchLoad {
  bool driven;                         // the torque is the new one (else it is not written)
  float torque;
  bool assisted;                       // the time remained: `remaining` is the new value (else it is not written)
  float remaining;
};

inline ClutchLoad clutchLoad(const ClutchLoadInputs& in) {
  ClutchLoad out{};
  out.torque = in.torque;
  out.remaining = in.remaining;
  if (!in.driven) return out;
  out.driven = true;
  out.torque = in.torque + in.clutchTorque;
  if (!launchAssistActive(in.remaining)) return out;
  out.assisted = true;
  if (in.limit <= kClutchLimitStraight) {
    out.torque = out.torque + ((((in.remaining / in.limit) * in.share) * in.straightScale) / in.straightDivisor);
  } else {
    const float ratio = in.remaining / in.limit;
    const float squared = ratio * ratio;
    out.torque = out.torque + (((squared * in.share) * in.squaredScale) / in.squaredDivisor);
  }
  const float runDown = in.remaining - in.timeStep;
  out.remaining = runDown < 0.0f ? 0.0f : runDown;
  return out;
}

// The level starts at one: it is zero, the count is two or more, and the car's blocking word is zero.
inline bool levelStartsAtOne(float level, std::int32_t count, float blockingWord) {
  return level == 0.0f && kLevelStartCount <= count && blockingWord == 0.0f;
}

}  // namespace kamata::sim
