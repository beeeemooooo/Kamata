#pragma once
// Screen 0D, VS entry (second dispatcher) (docs/behaviour/menus/vs_entry.md): a stub until its function is ported (K8 U0d).
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepVsEntry(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
