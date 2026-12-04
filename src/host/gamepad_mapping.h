#pragma once
// A gamepad's buttons and axes as the controls of the game's pad (docs/behaviour/pads.md 4.6): the first player's analog pad and the second player's digital one. Pure: the window reads the device into a
// `GamepadReading` (live/window.cpp) and these say what the game's pad makes of it, so the mapping is tested without a device. `PadLayout::Game` (the default) is the game's own setup for the DualShock: Cross
// and Square are the pedals, Triangle the view, L1 and R1 the gears and **L2 and R2 the look back** (the setup's inputs 7 and 8); the triggers are L2 and R2. `PadLayout::Analog` (ours) gives the triggers'
// travel to the throttle (R2) and the brake (L2) and puts the look back on Circle (ours). In both, the menus read the game's own buttons: Start and Cross decide, Triangle cancels (0x20FA88's
// masks 0x840 and 0x10), and Circle does nothing in the game's layout, as on the game's DualShock (playtest 6: Circle went back and Triangle did not). Ours in both: the left stick's and the triggers' scaling to the pad's bytes.
#include <cstdint>

#include "host/control_state.h"
#include "host/pad_layout.h"

namespace kamata::host {

// What a gamepad reports in a tick, in the device's terms (SDL's: the face buttons by position, the sticks -32768 to 32767, the triggers 0 to 32767).
struct GamepadReading {
  bool dpadLeft = false, dpadRight = false, dpadUp = false, dpadDown = false;
  bool south = false, east = false, west = false, north = false;   // Cross, Circle, Square, Triangle on a DualShock
  bool start = false, leftShoulder = false, rightShoulder = false;
  bool back = false;   // the Back/Select button (the Steam Deck's View button): the settings menu's, not the game's
  std::int16_t leftX = 0, leftY = 0;
  std::int16_t leftTrigger = 0, rightTrigger = 0;
};

// The first player's gamepad over the keyboard's `state` (a key or a button either way): the analog pad's report (`gamepad`, the stick, the pedals' pressures) and the buttons.
void applyFirstGamepad(const GamepadReading& pad, PadLayout layout, ControlState& state);

// The second player's gamepad, a digital pad (the stick steers by its direction; in the analog layout a trigger past a quarter of its travel is its pedal), over the keyboard's `second`.
void applySecondGamepad(const GamepadReading& pad, PadLayout layout, SecondPad& second);

}  // namespace kamata::host
