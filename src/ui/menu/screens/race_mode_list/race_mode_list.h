#pragma once
// Screen 1A, the race mode list with its unlock gate (docs/behaviour/menus/race_mode_list.md): `0x275678` (the step, which the dispatcher calls at its tail for any tick that ends on screen 0x1A) and `0x2750B0`
// (its drawing).
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

inline constexpr std::uint32_t kRaceModeListScreen = 0x1A;

// The registry's step: the dispatcher reaches screen 0x1A with the group and screen words and the step runs `0x275678`.
MenuResult stepRaceModeList(MenuKit& kit, std::size_t row);

// The dispatcher's tail (`0x250318`): after any screen's case, a tick that ends with the screen word 0x1A runs `0x275678` once more. A screen that enters 0x1A (the carousel) calls this at the end of its
// own step. It finds its own pool row.
MenuResult tailRaceModeList(MenuKit& kit);

}  // namespace kamata::ui::menu
