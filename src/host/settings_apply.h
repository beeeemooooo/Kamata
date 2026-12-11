#pragma once
// What a change in the settings menu does to the running game (ours, docs/SETTINGS_PLAN.md 2.3, piece S4): the row's new value, as kamata.ini writes it, goes to the run through `LiveSettings`, or waits for a restart.
// Which settings change live is decided here, by value and not by row (owner, 2026-12-04):
//  - the screen mode, the full-screen resolution, the window size, the pad layout and the rumble switch change at once;
//  - a plain rate (the display's or a fixed one) changes at once; **uncapped and VRR are saved and take a restart**, even where the call would work;
//  - the extra chase camera and the graphics choices made at a race's load (texture filtering, ray-traced shadows and reflections, lighting) are in force **for the next race**: the player's races are prepared with the options
//    the player stage holds, which the run's `LiveSettings` calls update (a device without ray queries still falls back at that load, with a line); the race in place keeps its own;
//  - anti-aliasing, the adapter, frame latency, sound, the log, draw distance and load threads take a restart: no channel carries a new value into them yet (docs/status/settings/s3-s4.md);
//  - any `LiveSettings` call that returns an error means the change takes a restart, and it is still saved.
// A setting the command line gives is not applied: the switch wins for this run (the menu's row says so), and the file still changes.
#include <string>

#include "host/live_settings.h"
#include "host/rate_choice.h"
#include "host/settings_menu.h"

namespace kamata::host {

// What the run has now of the settings whose call needs the other half (a rate is set with the VRR the run has: VRR itself never changes live).
struct RunPacing {
  RateChoice rate;
  bool variableRefresh = false;
};

// Applies the change of `row` (`written` is its new value) through `live` (null: nothing changes live). Returns whether the run has the value now; `report` says in a sentence what happened (for the log).
Applied applyChange(LiveSettings* live, const SettingsRow& row, const std::string& written, bool setByCommandLine, RunPacing& pacing, std::string& report);

}  // namespace kamata::host
