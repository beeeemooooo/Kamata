#pragma once
// `kamata --race --deterministic` and `--shot` (K3 plan 3.10, PLAN 7.1): the race on a device with no window and no display. The display is a counter clock that moves one picture's
// period for each picture, one picture to a tick or N, the alpha of each from the pacer's table, every picture into an offscreen target; nothing ever waits, so the run is the same
// every time and goes as fast as the machine does. `--shot T` writes the last picture of tick T as a PNG and prints its pixel hash: two runs on the same adapter and driver give the
// same hash (the gate's `--shot` item).
#include "host/live/failure_report.h"
#include "host/options.h"
#include "host/race_start.h"

namespace kamata::host::live {

// Runs the race `options` describe (options.deterministic set) and prints what it did. Exit codes as `host/race_command.h`. A failure of the run is left in `failures`.
int runDeterministic(const RaceOptions& options, FailureSlot& failures);

// The race `start` names (a choice of the game's menus, K8 H1) run the same way, over the designed pads, for the designed race's length: `options.shot` is the race's tick whose picture is written. Run it inside `guarded`.
int runDeterministicRaceOf(const RaceStart& start, const RaceOptions& options);

}  // namespace kamata::host::live
