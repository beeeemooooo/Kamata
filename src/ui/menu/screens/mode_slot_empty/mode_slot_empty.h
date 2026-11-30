#pragma once
// Screen 1E, mode slot with no function (a mode name is shown) (docs/behaviour/menus/mode_slot_empty.md): a stub until its function is ported (K8 U0d).
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepModeSlotEmpty(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
