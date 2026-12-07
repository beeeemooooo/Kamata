#pragma once
// Screen VS07, VS: player 1 gearbox page, 0x2B5AF8(0) (docs/behaviour/menus/vs_state_07.md).
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepVsState07(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
