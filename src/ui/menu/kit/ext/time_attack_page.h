#pragma once
// K8 U6: the Time Attack runner's first page (`0x280E38(count)`): the title lines, the list of the course kinds (STANDARD, EXTRA, DUEL: `count` of them) with its selection bar, the rule and the class screen's backdrop
// `0x262298(1, 0)` (`runner::classBackdrop`, the Grand Prix class screen's own backdrop with the picture 1). A free function over `MenuKit&` (docs/behaviour/menus/runner_time_attack.md).
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext {

void timeAttackClassPage(MenuKit& kit, int count);   // 0x280E38

}  // namespace kamata::ui::menu::kit::ext
