#pragma once
// Screen 15, game mode carousel (docs/behaviour/menus/mode_carousel.md): the dispatcher's inline case 0x15 and `0x274BB0` (K8 U1b, written; the row waits for the prelude's strips).
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepModeCarousel(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
