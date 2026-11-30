#pragma once
// Screen R0, results dispatcher (docs/behaviour/menus/results_dispatch.md): a stub until its function is ported (K8 U0d).
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepResultsDispatch(MenuKit& kit, std::size_t row);

// The results handler of a race mode (the hub's mode word), without the dispatcher's drawing state: the one routing the dispatcher (0x274018) and the pause's retire (0x25CCC0, states 2 and 3) share.
// A mode the dispatcher's switch has no case for (the demo, 8, and a word no writer produces) is answered as the game answers it: 0, nothing done (`0x274018` returns its initial 0 and `0x212DA8`'s default clause
// takes it); the answer is a `Stay`. No path reaches it (docs/behaviour/menus/results_dispatch.md), so it is a named refusal (`refuseModeWithoutResults` in the .cpp), not a gap.
MenuResult stepResultsOfMode(MenuKit& kit, std::size_t row, std::uint32_t modeWord);

}  // namespace kamata::ui::menu
