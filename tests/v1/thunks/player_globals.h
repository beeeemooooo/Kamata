#pragma once
// Words of the game's data the per-car tail stages (conversion group D) read, named once (docs/behaviour/simstate.md 7.6): the two speed floors of the
// wheel particles and the two thresholds of the player's flags, floats of the data section below the global pointer. The game's state word is
// course_globals.h's `kGameState`.
#include <cstdint>

#include "course_globals.h"
#include "sim/player_sound_stage.h"
#include "sim/player_status_stage.h"
#include "sim/spark_trigger_stage.h"
#include "sim/wheel_particle_stage.h"
#include "thunk.h"

namespace kamata::v1::globals {

inline constexpr std::uint32_t kFirstParticleFloorFromGp = 0x7D34, kSecondParticleFloorFromGp = 0x7D30;
inline constexpr std::uint32_t kFlagsLevelThresholdFromGp = 0x7D2C, kFlagsSpeedThresholdFromGp = 0x7D28;

inline sim::WheelParticleFloors wheelParticleFloors(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - kFirstParticleFloorFromGp), call.readFloat(gp - kSecondParticleFloorFromGp)};
}

inline sim::PlayerFlagsSetup playerFlagsSetup(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - kFlagsLevelThresholdFromGp), call.readFloat(gp - kFlagsSpeedThresholdFromGp)};
}

// The floats of the over-rev and excursion marks of the player's sound (the limit, floor and scale of the excursion).
inline constexpr std::uint32_t kOverRevMarkScaleFromGp = 0x79BC, kExcursionLimitFromGp = 0x79B8, kExcursionFloorFromGp = 0x79B4, kExcursionScaleFromGp = 0x79B0;
inline constexpr std::uint32_t kSparkSpeedLimitFromGp = 0x7D38;

inline sim::PlayerSoundConstants playerSoundConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - kOverRevMarkScaleFromGp),
          {call.readFloat(gp - kExcursionLimitFromGp), call.readFloat(gp - kExcursionFloorFromGp), call.readFloat(gp - kExcursionScaleFromGp)}};
}

inline sim::SparkTriggerConstants sparkTriggerConstants(Call& call) { return {call.readFloat(call.globalPointer() - kSparkSpeedLimitFromGp)}; }

}  // namespace kamata::v1::globals
