#pragma once
// The results' name entry (the 99 trial's state 0xE of `0x271BE8` and the Time Attack's state 0xC of `0x26F6E0` run the same code with their own call sites): up and down change the letter under the cursor, left and
// right move it over the eight places and OK, the decision on a place jumps the cursor to OK and the decision on OK takes the name. The typed name is the record's short name (`0x1E2D174`).
#include <cstdint>

#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::results {

struct NameEntrySites {
  Site hint;          // the hint strip's set (0x2C09A8(0x10))
  Site cursorNav;     // the cursor's list (9 places, left and right)
  Site letterNav;     // the letter's list (0x5F letters, up and down)
  Site confirm;       // the decision
};

// One tick of the entry. True on the tick the name is taken: the typed name is trimmed already (trailing spaces cleared from the eighth place down), the caller moves on. `textId` is the info line's text (the word 0x1E3083C).
bool stepNameEntry(MenuKit& kit, std::uint32_t textId, const NameEntrySites& sites);

}  // namespace kamata::ui::menu::kit::ext::results
