#pragma once
// Screen R10, results: Time Attack (docs/behaviour/menus/results_time_attack.md): the handler `0x26F6E0` the results' dispatcher calls for race mode 2, and the pause's retire in state 3 (its page is `0x26E0C8`,
// `results_time_attack_page.h`). States 0xB the list (RESULT, SECTION, REPLAY, NEXT; the password of a finished run), 0xC the name entry of a new record, 0xD the choice (RETRY, TA MENU, EXIT, with the two tables of
// the five best), 0xE the leave, 0xF the YES / NO confirm.
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepResultsTimeAttack(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
