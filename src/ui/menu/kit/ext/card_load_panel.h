#pragma once
// The load machine's panel `0x2AFEE0` (card_load.h), private to card_load*.cpp.
#include "ui/menu/kit/ext/card_load.h"

namespace kamata::ui::menu::kit::ext::card_load {

// `0x2AFEE0(fill)`. The load mode: the title and its two lines, the full-screen fill when `fill`, the file list and the save slots' scene while the list shows. The other mode: the VS slot panel's title strip
// (the caller's), the fill, "MEMORY CARD SLOT n" and the line sliding in, and while the list shows "PLAYER" with the player's digit in 3D letters, the panel sprite and the file list's 3D rows.
void drawPanel(MenuKit& kit, Local& local, const Caller& caller, bool fill);

}  // namespace kamata::ui::menu::kit::ext::card_load
