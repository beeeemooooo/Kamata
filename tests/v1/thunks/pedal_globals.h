#pragma once
// Words of the game's data that the pedal and steering stages (conversion group D) read, addressed from the global pointer and named once
// (docs/behaviour/simstate.md 7.6): the scale of the force limit, the throttle's two divisors and the brake's three constants. A header of the
// group's own, because the groups touch no shared file. The time step is the world's (world_reader.h).
#include <cstdint>

#include "globals_fields.h"
#include "sim/constants/drivetrain.h"
#include "thunk.h"

namespace kamata::v1::globals {

inline constexpr std::uint32_t kForceLimitScaleFromGp = 0x7AAC;
inline constexpr std::uint32_t kThrottleRiseFromGp = 0x7AA8, kThrottleFallFromGp = 0x7AA4;
inline constexpr std::uint32_t kBrakeRiseFromGp = 0x7AA0, kBrakeThresholdFromGp = 0x7A9C, kBrakeScaleFromGp = 0x7A98;

inline float forceLimitScale(Call& call) { return call.readFloat(call.globalPointer() - kForceLimitScaleFromGp); }

inline sim::ThrottleConstants throttleConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - kThrottleRiseFromGp), call.readFloat(gp - kThrottleFallFromGp)};
}

inline sim::BrakeForceConstants brakeConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - kBrakeRiseFromGp), call.readFloat(gp - kBrakeThresholdFromGp), call.readFloat(gp - kBrakeScaleFromGp)};
}

}  // namespace kamata::v1::globals
