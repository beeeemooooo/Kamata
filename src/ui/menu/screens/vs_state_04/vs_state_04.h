#pragma once
// Screen VS04, VS: player 1 profile page, 0x2B4248(0) (docs/behaviour/menus/vs_state_04.md), with the card flow (LOAD); the card's error states stay unported.
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepVsState04(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
