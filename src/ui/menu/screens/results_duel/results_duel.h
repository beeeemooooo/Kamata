#pragma once
// Screen R4, results: duel / battle (docs/behaviour/menus/results_duel.md): `0x26D890` and its page `0x26D358`, the winner's medal scene included (K8 results scenes).
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepResultsDuel(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
