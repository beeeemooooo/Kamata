#pragma once
// `kamata --menus --shot T --out file.png [--size WxH] [--press BUTTON@TICK]...` (K8 H0): the game's menus alone on a device with no window, so that a picture of a menu tick can be made without a person. The menus start
// as the title's Start enters them; their tick t (0 is the first) is made over the controls of the --press script at t (the pads are the pad driver's, as in the window); tick T's calls go through the layer builder for the
// size's aspect and the HUD pass into an offscreen target, which is written as a PNG with its pixel hash. The deterministic run's counter clock is not needed: nothing is paced. Exit codes as `host/race_command.h`.
#include "host/live/failure_report.h"
#include "host/options.h"

namespace kamata::host::live {

int runMenusShot(const RaceOptions& options, FailureSlot& failures);

}  // namespace kamata::host::live
