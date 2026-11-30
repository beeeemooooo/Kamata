#pragma once
// Screen E0, the ending's set-up `0x237D78` (the attract list's handler 0x60003; docs/behaviour/menus/ending_setup.md): one state a tick, it clears the staff roll's words, starts the stream wait, reads the
// ending's pack (archive entry 900), starts the ending's music (track 0x17) paused, waits until it is ready and lets it go. Then it writes the handler 0x60004 (the staff roll) into the flow's handler word and
// returns `Exit` with that word as its code. It draws nothing.
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepEndingSetup(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
