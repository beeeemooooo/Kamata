#pragma once
// Screen 06, the controller page of port 0 (docs/behaviour/menus/controller1_setup.md): `0x2BA8E0(0)`, the page shared with screen 07 (`kit/ext/controller_page.h`; the screen's pool holds its words,
// `controller_page::kPoolAddresses`). States 0 to 9 and 25 are ported (K8 U4c and U4d, walks W4 and W48 to W53); states 10 to 24 (the pads of types 3 and 4) are not reached on Kamata and return `Unported` (D2010, accepted).
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepController1Setup(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
