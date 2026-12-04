#pragma once
// What the player presses to work the settings menu (ours, docs/SETTINGS_PLAN.md 2.2, piece S3): the presses (edges, with the keyboard's auto-repeat for the directions) the window saw since the last look, in the
// terms of the menu and not of a device. The window turns keys, the pad's d-pad, its left stick and its buttons into these in its event pump (`Window::takeOverlayKeys`); the menu's state machine reads them and
// knows no SDL. Depends on nothing.
#include <cstdint>

namespace kamata::host {

enum class OverlayKey : std::uint8_t {
  Select,         // F1 or the pad's Back/Select: opens the menu, and closes it
  Up, Down,       // the arrow keys or W and S, the d-pad, the stick: the row
  Left, Right,    // the arrow keys or A and D, the d-pad, the stick: the row's value
  Confirm,        // Enter or Space, the pad's Cross: the same as Right on a value (steps to the next one)
  Back,           // Escape or Backspace, the pad's Triangle or Circle: closes the menu
  PagePrevious,   // Q or Page Up, L1
  PageNext,       // E or Page Down, R1
};

}  // namespace kamata::host
