#pragma once
// Screen VS06, VS: player 1 engine page, 0x2B5040(0) (docs/behaviour/menus/vs_state_06.md).
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepVsState06(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
