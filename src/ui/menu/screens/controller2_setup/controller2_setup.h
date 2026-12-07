#pragma once
// Screen 07, controller 2 setup (docs/behaviour/menus/controller2_setup.md): the controller page of port 1, shared with screen 06 (`kit/ext/controller_page.h`; K8 U4c, U4d, walk W52). States 10 to 24 (the pads of types 3
// and 4) are not reached on Kamata and return `Unported` (D2010, accepted).
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepController2Setup(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
