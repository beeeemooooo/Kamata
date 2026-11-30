#pragma once
// Screen VS02, VS: page 2 (760 instructions) (docs/behaviour/menus/vs_state_02.md): a stub until its function is ported (K8 U0d).
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepVsState02(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
