#pragma once
// `kamata --menus --shot T --shots F1,F2,... --jump turntable|turntable-engine --out file.png` (playtest 4, O3): the status report's turntable with no flow, car 0's path (model 0) or engine 0's, the picture of each listed
// car or engine frame written to `<--out without .png>-<frame>.png` through the menus' scene painter, from made-up scene requests (a `TurntableSet` of car row 0, model 0 and engine 0, a `CarPaint` of
// `kTurntableShotPaint`, and the `Turntable` request of the phase at the frame), as the window draws the page. The set is built on a first picture at frame 0 (`<stem>-set.png`).
#include <cstdint>

#include "host/live/failure_report.h"
#include "host/options.h"

namespace kamata::host::live {

// `phase`: the turntable's drawing phase (`turntablePhaseOf`, host/turntable_jump.h). A failure of the run is left in `failures`.
int runTurntableShot(const RaceOptions& options, std::uint32_t phase, FailureSlot& failures);

}  // namespace kamata::host::live
