#pragma once
// K8 U6: the page that asks which kind of course a mode runs (STANDARD, EXTRA, and for the first runner DUEL): `0x280CC8(count)` its control and `0x280920(count)` its drawing, called one after the other by the
// Duel runner's state 2 (and by the runners whose course choice is this list). The page's list is the block's selection `0x1E30830`; its picture pair uses the previous selection `0x1E30838`. The control hands over by
// moving the runner's state word `0x1E30804` (confirm: +1 and the record's mode half `0x1E2D14C` = the selection; cancel: -1). A free function pair over `MenuKit&` (docs/behaviour/menus/duel_pairing.md).
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext {

void courseTypeControl(MenuKit& kit, int count);   // 0x280CC8
void courseTypeDraw(MenuKit& kit, int count);      // 0x280920

}  // namespace kamata::ui::menu::kit::ext
