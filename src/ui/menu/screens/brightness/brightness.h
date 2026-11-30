#pragma once
// Screen 0A, the options' brightness page (docs/behaviour/menus/brightness.md): the dispatcher's case 10, `0x292440` with its drawing `0x292128`. A fixed test pattern of grey steps to set the television by; the page
// changes nothing and leaves with either button. Ported from the decompile, walk W2.
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepBrightness(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
