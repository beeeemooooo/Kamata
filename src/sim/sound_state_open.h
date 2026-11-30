#pragma once
// The sound a run starts with, over the sound state alone (the part of `sim::setup` that does not need a race): the groups the loader made copied into the table the sound code reads, the options' stereo word,
// the ramps at their levels (the sound reset 0x29A460) and the three streamed slots opened and silent (the stop-all 0x2965D8 and the set-up 0x2A0E48, D671, D683). A run with no table of sounds does nothing.
// The race's set-up calls this and then starts the cars' sound; a run with no race (the menus' sound, K8 A1) calls it alone.
#include "sim/sim_data.h"
#include "sim/sound_state.h"

namespace kamata::sim {

// `sound` must be a state just made (no voice keyed on). Refuses a loader that made more groups than the table holds.
void openSoundState(SoundState& sound, const SoundData& data);

// The options' volume settings changed while the sound runs (`0x2993E0` tail-jumps to `setRampLevel` `0x294D20`): ramps 0 to 2 take the level of their new step at once, as the menus' sound does
// (`MenuSound::setOptionLevel`). The caller has changed `data.rampLevels.selector`. A run with no table of sounds does nothing.
void applyOptionLevels(SoundState& sound, const SoundData& data);

}  // namespace kamata::sim
