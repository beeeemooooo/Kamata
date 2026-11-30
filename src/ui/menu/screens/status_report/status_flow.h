#pragma once
// The status report's states 0 to 9 (the dispatcher's inline range 0x24F868 to 0x24FEE0, the page `0x24DE90` and the turntable's driver `0x27F8F8`). W1 never reaches them (the walk enters at state 10), so they are
// written from the disassembly and not proved by a row (docs/behaviour/menus/status_report.md). State 10, the one the walk proves, is in status_report.cpp.
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

// One tick of state 0 to 9 (the state word is the caller's to check). `row` is the screen's pool.
MenuResult stepStatusStates(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
