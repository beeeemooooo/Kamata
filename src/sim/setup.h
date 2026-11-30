#pragma once
// `sim::setup` (docs/behaviour/setup-and-seed.md 5 and 9.5, batch S5): the set-up of a race as plain calls over a state and the data, in the order of
// 0x213D58 (and of the line-up the loader makes before it and of 0x218FA8 after it for the demo). From a zero `SimState`, a `RaceConfig` and a 16-bit seed it
// builds the state the first call of the update tree sees; nothing of the original's machine is in it. What the original does there that the simulation
// never reads (the view and camera, the option table, the effect buffers, the pad slots, the sound start, the colours, the clocks and settings words of the
// world record) is not done: the ledger's `skip` rows (docs/ledger/setup-ledger.tsv) and setup-and-seed.md 12.3.
#include <cstdint>

#include "sim/events.h"
#include "sim/race_config.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"

namespace kamata::sim {

// Sets `state` up for the race `config` describes. The state is cleared first (the original clears the hub and the world record, `SimState{}`). `seed` is the
// start of the game's first random stream (the low 16 bits of a timer in the original, setup-and-seed.md 7.8); the second stream and every car's own follow from
// it by the game's own rules (5.2, 6). Throws `SimFault`, with the reason, when the configuration cannot be built (a count beyond the pool, a course of no nodes,
// a start line outside the course: the original goes past its tables) or when a function of the tree that the placement calls does; the state is then not one
// to go on from (sim_fault.h).
//
// What the set-up asks of the sound driver before the first tick (the race's music: the stop of what played and the start of the course's stream, paused) is appended to `setUpEvents.sound`:
// the caller says what it does with them. `host::RaceSession` hands them out with the first tick's events; the integration branch feeds those to the sound adapter (no audio consumer is on this
// branch).
void setup(SimState& state, const SimData& data, const RaceConfig& config, std::uint16_t seed, Events& setUpEvents);

}  // namespace kamata::sim
