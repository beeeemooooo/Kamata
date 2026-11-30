#pragma once
// What the mixer said of the streams since the last tick, applied to the simulation's state (sound_stream.h `StreamProgress`; sound_stream_callbacks.h): at the start of the tick, before the
// cars' sound and the flush (docs/behaviour/streams.md 5: in r4 all but 1.3 % of the original's callbacks arrive before the tick's sound code or after the tree's reply). The events they make
// go to the tick's `Events`.
#include "sim/events.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"
#include "sim/sound_stream.h"

namespace kamata::sim {

// The order, a rule of this program (ours, D666): the slots that were prepared, then the pages the voices consumed (round by round, each round a refill of the slots that have a page left to
// give), then the slots that finished; inside each step the highest slot first, as the original's loop over the voices does. The disc reads the game asked for are done before each step
// that reads them (the stream source does not block). With no table of sounds it does nothing (D68: such a run has no streams). Refuses a mask beyond the three slots and more pages than
// a tick can hold.
void stepSoundStreams(SimState& state, const SimData& data, const StreamProgress& progress, Events& events);

// The same over the sound state and tables alone (the menus' sound, K8 A1); the form above is this one over `state.sound` and `data.sound`.
void stepSoundStreams(SoundState& sound, const SoundData& data, const StreamProgress& progress, Events& events);

}  // namespace kamata::sim
