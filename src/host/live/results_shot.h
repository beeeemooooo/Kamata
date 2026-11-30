#pragma once
// `kamata --menus --shot T --shots T1,T2,... --jump <scene> --out file.png [--press confirm@N]` (playtest 4 O4, the results scenes): a results award scene with no race (`host/results_jump.h`: standings, duel,
// eat-it, trial99), the picture of each listed tick written to `<--out without .png>-<tick>.png` through the menus' scene painter, as the window draws the results. The results' ticks are counted from 0; NEXT
// (or OK) is the Cross of the press script.
#include "host/live/failure_report.h"
#include "host/options.h"

namespace kamata::host::live {

// `options.jump` names a results scene (`resultsSceneOf`); otherwise it says so and fails. A failure of the run is left in `failures`.
int runResultsShot(const RaceOptions& options, FailureSlot& failures);

}  // namespace kamata::host::live
