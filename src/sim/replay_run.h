#pragma once
// The view's side of a tick of the game's Replay (K6 M3b, docs/behaviour/replay.md 3; the game's 0x216620 from its camera on): the replay's camera (`0x2413D8`: the course's recorded shots, and the two
// free views), the listener's spot (`0x2169E0(0, 0)` with the demo's branch), the draw selection for the car the replay shows, the tint and the particle permission the update's next tick reads, the light
// trails and the spark log. A replay is not a viewed race (`isViewed`: `Race::silence` is 1), so the race's `stepView` does not run in it; this is the replay's own, over the same `ViewRun`.
// The cars' particle permission is what matters most: without it the update's wheel particles draw from the car's own random stream differently from the race's, and the playback drifts from the
// race by units in the last place (D1109, measured in K6 M3a).
#include "sim/events.h"
#include "sim/pad_setup.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"
#include "sim/view_run.h"

namespace kamata::sim {

// 0x216408's camera words (`0x240F68`: the flyover's and the demo camera's words from 0x1D691B0, 0x50 bytes, cleared) and the light trails' clear (`0x229080`): the replay's camera starts from its first
// view with no record picked and the followed car 0. Called once, in the tick the Replay starts.
void startReplayView(ViewRun& run);

// One tick of the replay handler's view side, after `stepReplayHandler`: first the start signal and the roadside signs (`0x2210C8`, from the words the handler read where the game calls it:
// `ReplayRun::signalInput`), then the camera on. The camera's buttons are read from `state.pads[0]`, the live pad of the tick (a playback reads no pad for the cars: their words are the tape's).
// Throws `SimFault` as the camera and the selection do.
void stepReplayView(SimState& state, const SimData& data, const ViewData& view, ViewRun& run, const PadSetups& setups, const StartSignalInput& signal, Events& events);

}  // namespace kamata::sim
