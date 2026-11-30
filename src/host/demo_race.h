#pragma once
// The demo race of the attract loop (docs/behaviour/flow.md 5.3): the first demo the game shows, as a start block of the same shape a replay's is. The words are the menu's and the demo script's (the hub's mode
// 8, the course group 3 in direction 0, ten computer cars, no player) and the set-up's. The cars' entries and specifications are read from the executable by the loader, not written here; the group, the seed and the
// ramp word were read once from the oracle's snapshot of that demo (`fs-demo-stock`, tick 4602) and are written down in demo_race.cpp with their ends (D544): the program never reads the oracle. Not the player's race, not a replay.
#include <cstdint>

#include "host/demo_plan.h"
#include "host/race_session.h"
#include "host/race_sound.h"
#include "host/race_start.h"
#include "sim/pad_setup.h"
#include "sim/race_run.h"

namespace kamata::host {

// The words of the demo `plan` names (D810): the group, the sub, the sound ramp word, the cars, the saved seed and the frame word. `config.libraryRandom` is a
// stand-in: the flow's stream, which the load's `srand` set (demo-selector.md 5), replaces it at the demo's first tick (flow.md 5.5).
RaceStart demoRaceStart(const DemoPlan& plan);

// The input of the demo's tick `tick` (from 0 for each entry): idle pads and the frame word counting from `firstFrameWord` (the plan's). One definition for the flow's screen, the tool and the tests.
sim::TickInput demoTickInput(std::uint32_t tick, std::uint32_t firstFrameWord);

// One heard tick of the demo (K8 A2): `demoTickInput` with what `sound` said of the tick before (`RaceSound::readBack`; at rest when `sound` is null), the session's `stepDemo`, then `sound` renders the tick's block, as
// `stepTick` does for a race. A refused tick renders nothing. One definition for the flow's screen and the tests. Returns whether the tick was the demo's last; it makes no hashes (the flow reads none, K10 demo race):
// a caller that wants them takes `session.hashes()` after it.
core::Outcome<bool> stepHeardDemo(RaceSession& session, RaceSound* sound, std::uint32_t tick, std::uint32_t firstFrameWord, bool start);

// The pad setups of the demo: nobody holds a pad; the same designed ones as the default race (`defaultPadSetups`).
sim::PadSetups demoPadSetups();

}  // namespace kamata::host
