#pragma once
// The options' volume settings in a race's tables of levels: ramps 0 to 2 take the steps (the bytes at 0x334380), ramp 3 has no setting of the record's and keeps the executable's. No career in it: `record_sound_steps.h`
// makes the steps from the player's record.
#include <cstddef>
#include <string>

#include "core/live_sound_steps.h"
#include "core/status.h"
#include "sim/sound_ramp_levels.h"

namespace kamata::host {

// A step beyond the 16 of the tables is refused, as the loader refuses a selector (`loadRampLevels`): the game would read past its table. Changes nothing when it refuses.
inline core::Status applySoundSteps(sim::RampLevels& levels, const core::LiveSoundSteps& steps) {
  for (std::size_t ramp = 0; ramp < steps.size(); ++ramp)
    if (steps[ramp] >= sim::kLevelSteps) return core::failed("the options' volume setting of ramp " + std::to_string(ramp) + " is " + std::to_string(steps[ramp]) + ", beyond the table of " + std::to_string(sim::kLevelSteps) + " steps");
  for (std::size_t ramp = 0; ramp < steps.size(); ++ramp) levels.selector[ramp] = steps[ramp];
  return core::done();
}

}  // namespace kamata::host
