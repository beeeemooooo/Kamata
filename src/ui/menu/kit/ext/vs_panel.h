#pragma once
// D2009, the VS menu: the slot panel's title strip and the rule pages' arrows, in the game's own argument order (`0x2B1368`, `0x2B12C8`). The frame lane implements them (vs_panel.cpp); the player lane's pages call them too.
#include <cstdint>

#include "ui/menu/kit/ext/vs_machine.h"
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::vs {

// `0x2B1368(title, titleColour, sub, subColour)`: the slot panels' title strip (the rules and the players' pages): the bars sliding in from the right, the rule below them and, once the strip's counter (the halfword
// `kStripCounter`) is past 0x24, the title and the sub title (the second only when its first byte is not 0) in the colour entries `titleColour` and `subColour`. `title` and `sub` are the game's addresses of the two
// strings (read from the user's executable). Steps the counter up to 0x36.
void slotPanel(MenuKit& kit, Pool& pool, std::uint32_t title, int titleColour, std::uint32_t sub, int subColour);

// `0x2B12C8`: the four arrow timers (`kArrowTimersFirst` to `kArrowTimersLast`) one tick on: past 10 they reset to 0, and a timer that is running counts up.
void stepArrowTimers(Pool& pool);

// The two arrows beside a rule and the timers' step, as the rule pages draw them (`0x274810(x, y, 0x14, 2 or 3, colour)` twice, then `0x2B12C8`): the colour entry is 0xF0 while the arrow's timer is running, else
// 0xF5. The sites are the page's own.
struct ArrowSites {
  Site leftColour = 0, left = 0, rightColour = 0, right = 0;
};
void arrowPair(MenuKit& kit, Pool& pool, int leftX, int rightX, int y, const ArrowSites& sites);

}  // namespace kamata::ui::menu::kit::ext::vs
