#pragma once
// 0x284EE8: the backdrop the New Entry pages and the factory's colour page draw last: two rules, the scan lines, a wash and four rows of tiles that turn with the frame counter (entry_backdrop.cpp).
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::entry {

void backdrop(MenuKit& kit);

}  // namespace kamata::ui::menu::kit::ext::entry
