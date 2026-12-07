#pragma once
// Screen 1B, the mode runner of the Grand Prix (docs/behaviour/menus/runner_grand_prix.md): `0x2824B0`. Its state word `0x1E30804` picks the sub-screen: 0 and 1 the class and round, 2 the car select, 3 and
// 4 the course card; from 5 the game's Now Loading, which in Kamata is the flow's loading screen: the runner ends there with a typed `RaceStart` result.
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

// (The words of the `RaceStart` result this runner returns on the tick its state word becomes 5, `race_start::`, are `machine/menu_screen.h`'s, next to `MenuResult`.)
MenuResult stepRunnerGrandPrix(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
