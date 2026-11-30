#pragma once
// The sound flush over the simulation's state (sound_flush_stage.h): what a tick runs before the update tree when the run has sound (a table of sounds: `SoundData::hasTable`),
// handing its events to the tick's `Events`. It is not part of `sim::step`: the original runs it from the cars' sound, in the main loop, and the tree's own snapshots
// (V1) are taken after it.
#include "sim/events.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"
#include "sim/sound_report.h"

namespace kamata::sim {

// Runs the flush with the mixer's report; with no table of sounds it does nothing (D68: such a run has no voices).
void stepSoundFlush(SimState& state, const SimData& data, const SoundReport& report, Events& events);

}  // namespace kamata::sim
