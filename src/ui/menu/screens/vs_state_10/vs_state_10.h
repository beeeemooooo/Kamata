#pragma once
// Screen VS10, VS: player 2 engine page, 0x2B5040(1) (docs/behaviour/menus/vs_state_10.md).
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepVsState10(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
