#pragma once
// The levels the sound ramps are raised to (0x299388, K4 Q4c, docs/behaviour/fields-sound.md 5): each of the ramps 0 to 3 has a table of 16 levels, one for each step of the volume setting
// the options keep (a byte for each ramp, 0x334380), and ramp 4 is always full. The tables are made once at the game's start from one base level for each ramp (0x29BB88): the loader
// makes them (`load::loadRampLevels`, the maths of decibels is not the simulation's), the selectors are the options' and the loader gives their defaults. Pure functions of values.
#include <array>
#include <cstddef>
#include <cstdint>

#include "sim/car_sound_constants.h"
#include "sim/sim_fault.h"

namespace kamata::sim {

inline constexpr std::size_t kLevelRamps = 4, kLevelSteps = 16;
inline constexpr std::int32_t kFullRamp = 4;                   // the ramp whose level is not a setting
inline constexpr std::uint16_t kFullRampLevel = 0xFFFF;

struct RampLevels {
  std::array<std::array<std::uint16_t, kLevelSteps>, kLevelRamps> table{};  // the level of step `s` of ramp `r`: the low half of the original's word
  std::array<std::uint8_t, kLevelRamps> selector{};                         // the step each ramp's setting names
};

// The same words as the cars' sound reads them (`0x299388` reads both the tables at 0x1E37468 and the selector bytes at 0x334380; `followMusicLevel` also reads the voice's byte at 0x334381 itself): the choice and the 16 levels of each of the four ramps. There is
// one set of words in the game, so there is one in ours (the loader's tables and the options' selectors, `RampLevels`); the cars' sound takes this view of it.
inline SoundLevelOptions soundLevelOptionsOf(const RampLevels& levels) {
  static_assert(kLevelRamps == kOptionLevels && kLevelSteps == kOptionChoices, "the options' view has the shape of the ramps' tables");
  SoundLevelOptions options;
  options.choice = levels.selector;
  options.level = levels.table;
  return options;
}

// 0x299388: the level ramp `ramp` is raised to. The ramps the tree and the flow name are 0 to 4; another number is a read the original makes beyond its tables.
inline std::uint16_t rampLevel(const RampLevels& levels, std::int32_t ramp) {
  if (ramp == kFullRamp) return kFullRampLevel;
  if (ramp < 0 || static_cast<std::size_t>(ramp) >= kLevelRamps) throw SimFault("sound: the level of a ramp the game does not set");
  const std::uint8_t step = levels.selector[static_cast<std::size_t>(ramp)];
  if (step >= kLevelSteps) throw SimFault("sound: a volume setting beyond the table");
  return levels.table[static_cast<std::size_t>(ramp)][step];
}

}  // namespace kamata::sim
