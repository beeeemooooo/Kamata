#pragma once
// Screen 05, the options menu (docs/behaviour/menus/options_menu.md): the game's `0x290FF0`, reached from the main menu (item 4) and from the mode carousel (item 5). States 0 and 1 load the options' resources
// and fade in, state 2 is the list of seven items (the two controllers, sound, screen position, the test pattern, the music player, exit). Ported from the decompile, walk W2.
#include <array>
#include <cstddef>
#include <cstdint>

#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepOptionsMenu(MenuKit& kit, std::size_t row);

namespace options_menu {

// The screen's own words, in order: its pool in `MenuState::screen` holds these as the game's words (the test module seeds them from the trace at a row's entry and compares them every tick). The game keeps them in
// its small-data area (gp = 0x33A670).
inline constexpr std::array<std::uint32_t, 1> kPoolAddresses = {0x334300};
enum PoolWord : std::size_t {
  kSteps,   // 0x334300 (gp - 0x6370): the opening's two steps done (the resources loaded, the fade finished)
};

// The pad identification word (`MenuPad::id`) a controller page needs.
inline constexpr std::uint32_t kPadIdForSetup = 0x6E;

}  // namespace options_menu

}  // namespace kamata::ui::menu
