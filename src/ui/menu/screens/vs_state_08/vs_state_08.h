#pragma once
// Screen VS08, VS: player 2 profile page, 0x2B4248(1) (docs/behaviour/menus/vs_state_08.md), with the card flow (LOAD); the card's error states stay unported.
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepVsState08(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
