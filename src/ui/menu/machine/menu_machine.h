#pragma once
// The dispatcher `0x24EF48` (docs/behaviour/menus.md 2): one call a tick. It adds one to the frame counter, runs the prelude the prelude word names, then switches on the group word: group 0 is the menus' first tick
// (the code of the dispatcher itself, no screen's), groups 2 to 5 look the screen up in the registry and step it. A group or screen no one has ported yet does nothing. The machine owns no state: it is a function of
// `MenuState`, the pads and the context.
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

// The state of a menu that has just been entered by the game's `0x24D1D8`: every word zero, the fade counters at their start. (The loader's states are the flow's.)
MenuState makeMenuStart();

// One tick. It clears the frame and the call counts itself. A tick that reaches something not ported returns `Unported` with the group, screen and prelude words, so a gap is never silent.
MenuResult stepMenu(MenuState& state, const MenuPads& pads, MenuContext& context);

}  // namespace kamata::ui::menu
