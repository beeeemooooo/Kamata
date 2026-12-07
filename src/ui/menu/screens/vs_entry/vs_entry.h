#pragma once
// Screen 0D, VS entry (second dispatcher) (docs/behaviour/menus/vs_entry.md).
#include "ui/menu/kit/ext/exe_tables.h"
#include "ui/menu/kit/ext/vs_frame_race.h"
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepVsEntry(MenuKit& kit, std::size_t row);

// The two-player race the VS menu chose, from the menus' state (the VS pool) and the executable's car table: what the host builds the race from when the menus answer with the two-player mode (`race_start::kMode` = 6).
// The pool's cars are valid (the players' pages choose them), so a car past the table is a contract violation.
kit::ext::vs::RaceChoice vsRaceChoice(const MenuState& state, const kit::ext::exe::CarRows& cars);

}  // namespace kamata::ui::menu
