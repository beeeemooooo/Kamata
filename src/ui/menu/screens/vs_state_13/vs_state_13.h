#pragma once
// Screen VS13, VS: leave to the main menu (returns 3) (docs/behaviour/menus/vs_state_13.md): a stub until its function is ported (K8 U0d).
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepVsState13(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
