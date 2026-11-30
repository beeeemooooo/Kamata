#pragma once
// Screen R10, results: two players (wins, game over, all retired) (docs/behaviour/menus/results_two_players.md): a stub until its function is ported (K8 U0d).
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepResultsTwoPlayers(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
