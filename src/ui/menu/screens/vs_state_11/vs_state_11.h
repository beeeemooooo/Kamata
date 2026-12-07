#pragma once
// Screen VS11, VS: player 2 gearbox page, 0x2B5AF8(1) (docs/behaviour/menus/vs_state_11.md).
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepVsState11(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
