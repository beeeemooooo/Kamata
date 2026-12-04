#pragma once
// The host's input layer: what a player does (`ControlState`) as the game's pad sample (`sim::PadSample`), the part the console's controller library played in the original
// (docs/behaviour/pads.md 1 and 4.2). A keyboard is a digital pad (type 0); a gamepad is the pressure-sensitive analog pad (type 2, the DualShock 2's report: the owner's recorded races are
// that type), whose sticks and button pressures the game's own scheme 2 reads (the left stick steers, the pressure of Cross and Square is the throttle and the brake). The bytes and bits
// are the game's own layout (`sim/pad_input.h`); no curve is applied here, a stick is scaled linearly to the byte the pad would report (gamepad_mapping.h).
#include "host/control_state.h"
#include "sim/pad_sample.h"

namespace kamata::host {

// The first player's pad as `controls` says. The second player's port is empty, unless `twoPlayers` (the two-player race): then a digital pad is plugged in there, with the keys of `controls.second`.
// The view button (`controls.triangle`) is the pad's Triangle, the game's view (pads.md 4.6).
sim::PadSamples controllerSamples(const ControlState& controls, bool twoPlayers = false);

// The view button pressed on top of what `pad` reports (ours: a scripted press of the view over the pads of a replay, `RaceSource::withViewPresses`): the Triangle's button bit, and its pressure when the pad is the analog one. An absent pad
// stays absent.
void pressViewButton(sim::PadSample& pad);

// The samples of a tick with no one at the controllers: a digital pad plugged in with nothing pressed (and, with `twoPlayers`, one at the second port too).
sim::PadSamples idlePadSamples(bool twoPlayers = false);

}  // namespace kamata::host
