#pragma once
// Screen E1, the ending and the staff roll `0x237ED8` (the attract list's handler 0x60004; docs/behaviour/menus/ending_credits.md, docs/status/k8/ending.md): one tick of a 14,674-tick script. Each tick it draws the
// letterbox bars, the title cards and the radio ticker (`0x247100`), the staff roll (`0x247690`: 209 lines scrolling up, drawn as text), starts the picture records of the table at 0x2FC8A8 into three slots
// (the pictures of the ending's pack, archive entry 900), steps the slots' fades, the screen's fade and the zoom, and draws the three pictures. The music stops at tick 0x3714; the table's end record, or Start,
// stops it, writes the menus' handler 0x50001 into the flow's handler word and returns `Exit` with that word. The bars, cards, ticker and pictures are helper calls of the game (`kit::ext::race::helper`) whose
// packets the trace cannot show; the pictures' section of the pack rides in the call's `extra[0]`. The words it keeps are the game's (kit/ext/ending_state.h), in this screen's pool.
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepEndingCredits(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
