#pragma once
// The list screens' selection bar `0x27C248(x, y, width)`, shared by the garage (`0x27C6F0`) and the factory (`0x28BAF8`): the cursor's mark, the two pairs of lines that grow to the right with the timer `0x1E30820`,
// their shadows, and the arrow strip that slides in from the right edge. The sites are the function's own (it is one function the callers jump into), so every caller's bar logs the same.
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::bar {

// `y` the selected row's y, `width` the width of its label in the label's font (the strip stops that far from the right edge). The game passes the hint's x as the first argument and does not read it. The strip is a
// direct packet (`view::garage_bar_packet`: a request, no call of the game's behind it).
void selectionBar(MenuKit& kit, int y, int width);

}  // namespace kamata::ui::menu::kit::ext::bar
