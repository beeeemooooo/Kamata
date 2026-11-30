#pragma once
// Screen VS00, VS: set-up of both players (docs/behaviour/menus/vs_state_00.md): a stub until its function is ported (K8 U0d).
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepVsState00(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
