#pragma once
// One tick of the demo race of the attract loop as the host runs it (the game's 0x2191F8; docs/behaviour/flow.md 5.4): the update over the pads (`stepRaceTick`), the demo's camera, the draw's selection for
// the car the camera follows, the tint, the particle permission, the light trails and the spark log, and the demo wrapper's clock with its fades. The view side's records are `ViewRun`'s, as a viewed race's.
// The scenery objects are stepped as a race's are (the wrapper calls `0x239740` too). The listener (`0x2169E0(0, 0)`, its silent branch: silent_listener.h) is stored after the camera, and the cars' sound of the next
// tick hears it with the camera's two notice bytes. The wrapper has no start signal, so `ViewRun::signal` stays at its first value. Throws `SimFault` as the stages do (a view or a shake of the demo camera that is not
// ported), and for a race that is not the demo (mode 8).
#include "sim/race_run.h"
#include "sim/view_run.h"

namespace kamata::sim {

// Returns whether this was the demo's last tick: the clock's end, or `start` (the pad's Start held; not in the music player's preview, `clockMode`). The camera draws from the state's own library random word, so the
// stream of the run stays one.
bool stepDemoRaceTick(SimState& state, const SimData& data, const ViewData& view, ViewRun& run, const PadSetups& setups, const TickInput& input, Events& events, bool start,
                      DemoClockMode clockMode = DemoClockMode::Attract);

}  // namespace kamata::sim
