#pragma once
// Screen VS12, VS: leave to the race (returns 2) (docs/behaviour/menus/vs_state_12.md): a stub until its function is ported (K8 U0d).
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepVsState12(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
