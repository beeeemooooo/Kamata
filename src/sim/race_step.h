#pragma once
// One tick of the race as the original runs it around the update tree (docs/behaviour/rules.md 1, census order of docs/research/k3-r0-census.md 1): the recording's
// input mode (0x216188), the particles' ageing (0x2090B8), the update tree (`step`), the rules (0x215578: lap and section of every car, the players' times), the recording's clock (0x2161F8), the
// mode machine (0x212118), the HUD driver and the race-start flyover's clock (intro_stage.h). `step` alone stays the tree, which the V1 lockstep checks; this is what a race calls. The pad driver, which runs
// before the tree in the original, is not here (the host gives the pads). Throws `SimFault` as `step` does, and for what the
// rules do not take yet: a two-player race, a lap table overrun, a checkpoint race's time extension.
#include "sim/events.h"
#include "sim/pause_choice.h"
#include "sim/race_outcome.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"

namespace kamata::sim {

class ReplayTape;

// `choice` is the pause menu's result (pause_choice.h): the host gives it in the ticks the race is paused and `None` otherwise; a choice made in a tick that is not paused is ignored.
// A race that has left (`raceHasLeft`) is not stepped again: a restart is a fresh state from the load, never a reset in place.
// `tape`, when given, records the race into the replay tape (replay_tape.h: the pool at the start tick, the players' driver words); a race with none records the words as events only.
void stepRace(SimState& state, const SimData& data, Events& events, PauseInput choice = {}, ReplayTape* tape = nullptr);

// The two halves of it, for the lockstep that checks the rules against the oracle's snapshots (which are taken at the tree's entry and exit): what runs before the
// tree (0x216188, then the ageing of the particles, 0x2090B8, in every mode) and what runs after it (0x215578, 0x2161F8, 0x212118). `stepRace` is the first, `step`, the second.
void stepRaceBeforeTree(SimState& state, const SimData& data, ReplayTape* tape = nullptr);

void stepRaceAfterTree(SimState& state, const SimData& data, Events& events);

// One tick of a race that is paused (the pause word is set): nothing of the race runs but the handler's tail, and the menu's result `choice` is applied (pause_choice.h).
void stepPausedRace(SimState& state, const SimData& data, Events& events, PauseInput choice);

}  // namespace kamata::sim
