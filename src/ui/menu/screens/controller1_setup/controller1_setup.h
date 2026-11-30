#pragma once
// Screen 06, the controller page of port 0 (docs/behaviour/menus/controller1_setup.md): `0x2BA8E0(0)`, the page shared with screen 07 (`kit/ext/controller_page.h`; the screen's pool holds its words,
// `controller_page::kPoolAddresses`). The first part is ported (K8 U4c, walk W4); the other states return `Unported`.
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepController1Setup(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
