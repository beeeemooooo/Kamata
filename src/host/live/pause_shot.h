#pragma once
// `kamata --menus --shot T --shot-race N --race-press BUTTON@TICK... [--race-shots T1,T2,...]` (K8 H3, ours): the race the menus chose, run through the player's race screen with the game's own pause (`GamePause`) over the
// controls of the --race-press script (race ticks), so that the paused race can be shown without a window: the picture of race tick N is written to `--out`, and of each tick of --race-shots to `<--out stem>-r<tick>.png`,
// each with its pixel hash. The race is drawn as the player's loop draws it (the scene, then the pause's layer over it).
#include "host/menu_setup.h"
#include "host/options.h"
#include "host/race_start.h"

namespace kamata::host::live {

// `setup` is the menus' (its record is the pause's: the sound page edits it); `race` the race to run.
int runPausedRaceShot(const RaceStart& race, const RaceOptions& options, MenuSetup& setup, career::Record& record);

}  // namespace kamata::host::live
