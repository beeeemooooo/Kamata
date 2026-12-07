#pragma once
// Screen VS05, VS: player 1 car page, 0x2B4458(0) (docs/behaviour/menus/vs_state_05.md).
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepVsState05(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
