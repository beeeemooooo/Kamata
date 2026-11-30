#pragma once
// `kamata --race` in a window (K3 plan 3.5, K3 G slice 2): the race prepared as for the headless run (host/prepared_race.h), a window, the device, a swap chain and the loop
// the presenter paces: for each picture the presenter says whether to step a tick and how far between ticks to draw, the frame recorder draws it into the swap chain's
// buffer, the presenter shows it, and its row goes to the frame log. The window can be made and never shown (`--hidden`), and the presenter can keep its own time (`--rate`),
// which is how the automated runs go: a flip on the owner's display is the announced display run (K3 plan section 9).
#include "host/live/failure_report.h"
#include "host/options.h"

namespace kamata::host::live {

// Runs the race `options` describe in a window and prints what it did. Returns the exit codes of `host/race_command.h`: 0 ran (and the replay hash equals `--expect` when asked),
// 1 a different hash or a tick the simulation refused, 2 an error (usage, no disc, no replay, a load, the device or the swap chain failing). A failure that ends the run is described in `failures`.
int runLive(const RaceOptions& options, FailureSlot& failures);

}  // namespace kamata::host::live
