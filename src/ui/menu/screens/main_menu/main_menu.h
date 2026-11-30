#pragma once
// Screen 04, the main menu (docs/status/k8/ledger-screens.md row 04): the dispatcher's group-2 case 4 (`0x24F070` to `0x24F27C`) and the three functions it draws with: `0x275E78` (the text and sprites), `0x2364F0` (the
// silhouette, a scene) and `0x276738` (the dot lattice and the scan lines).
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepMainMenu(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
