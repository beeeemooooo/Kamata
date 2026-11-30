#pragma once
// Screen 13, new entry: team name, driver name, save prompt (docs/behaviour/menus/new_entry_names.md): a stub until its function is ported (K8 U0d).
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepNewEntryNames(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
