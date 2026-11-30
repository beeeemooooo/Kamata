#pragma once
// `sim::step` (docs/PLAN.md section 8, K1; docs/behaviour/simstate.md 8.9, 9.9): one tick of the update tree over the state, from the data, appending what the
// tick hands to the renderer, the sound and the pad driver to `events`. Every function of the tree is bound to its stage (`BoundTree`, bound_tree.h:
// one member for each function, no virtual layer), the original's machine is nowhere in it. Throws `SimFault` when a function cannot go on (sim_fault.h): the state is then not one to
// go on from.
#include "sim/events.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"

namespace kamata::sim {

class ReplayTape;

// `tape`, when given, is the replay tape the tick records into and a playback reads from (replay_tape.h).
void step(SimState& state, const SimData& data, Events& events, ReplayTape* tape = nullptr);

}  // namespace kamata::sim
