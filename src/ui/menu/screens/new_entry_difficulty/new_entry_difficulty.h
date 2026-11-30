#pragma once
// Screen 12, new entry: difficulty (docs/behaviour/menus/new_entry_difficulty.md).
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepNewEntryDifficulty(MenuKit& kit, std::size_t row);

// The title (`0x283C80`) the New Entry screens share; the name entry (screen 0x13) calls it (U1a: a same-piece edit of this file so that nothing is written twice). The backdrop `0x284EE8` they and the factory
// share is the kit's (`kit/ext/entry_text.h`).
// `textSite` is the site of the title's last text, a tail call that keeps its caller's return address.
void drawNewEntryTitle(MenuKit& kit, Site textSite);

}  // namespace kamata::ui::menu
