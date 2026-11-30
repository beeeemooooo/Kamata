#pragma once
// The options' volume steps the player's record holds (`career::applied_options`: the volume bytes plus one, what the options' sound page and the load give `0x2993E0`).
#include <algorithm>

#include "career/record.h"
#include "career/rules/options.h"
#include "core/live_sound_steps.h"
#include "sim/sound_ramp_levels.h"

namespace kamata::host {

// A byte of a corrupt save can name a step past the tables (the page itself writes 0 to 14, steps 1 to 15). The game would read past its table; ours takes the last step, in the menus' sound and in the races alike (one
// rule: a save with such a byte neither refuses every race nor throws in the menus' sound).
inline core::LiveSoundSteps soundStepsOf(const career::Record& record) {
  const career::AppliedOptions options = career::applied_options(record);
  constexpr std::uint8_t kLast = sim::kLevelSteps - 1;
  return {std::min(options.level_0, kLast), std::min(options.level_1, kLast), std::min(options.level_2, kLast)};
}

}  // namespace kamata::host
