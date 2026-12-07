#pragma once
// Screen VS09, VS: player 2 car page, 0x2B4458(1) (docs/behaviour/menus/vs_state_09.md).
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepVsState09(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
