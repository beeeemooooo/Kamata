#pragma once
// Race-side results of the Free Run (race mode 3, K8 U6): the game's `0x270910`, the state machine the results' dispatcher (`0x274018`) calls for that mode, and its page `0x2706E0` (RETRY, FR MENU, EXIT; the figure of the
// run; the YES / NO confirm of EXIT). Docs: docs/behaviour/menus/results_free_run.md. Written from the disassembly, not walked.
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepResultsFreeRun(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
