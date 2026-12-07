#pragma once
// The library calls every hand-off to the race loader makes before it polls the loader (the music player's state 1 and 2, the VS menu's states 6 and 7): the sound reset `0x29A5F8` and the stream wait
// `0x2997F8`. Both are the sound library's own code, so their calls return to the same sites whichever screen calls them.
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext {

// `0x29A5F8`: the queue reset, the music stop, the stream wait and the stream voices' stop.
void soundReset(MenuKit& kit);

// `0x2997F8`: the race's bank set goes; the answer is always 1.
bool streamsQuiet(MenuKit& kit);

}  // namespace kamata::ui::menu::kit::ext
