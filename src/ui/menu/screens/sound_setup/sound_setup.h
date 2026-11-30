#pragma once
// Screen 08, the sound page of the options (docs/behaviour/menus/sound_setup.md): the dispatcher's case 8, `0x291D80` (the page's logic) then `0x2918F0` (its drawing). Three levels (music, effects, voice: 15 steps
// each) and the output (stereo or mono), written into the record and handed to the sound driver as they change (`0x2993E0`, `0x2993C8`); the decision keeps them, the cancel button puts back what the page found.
// Ported from the decompile, walk W2.
#include <array>
#include <cstddef>
#include <cstdint>

#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepSoundSetup(MenuKit& kit, std::size_t row);

namespace sound_setup {

// The screen's own words, in order (as `options_menu::kPoolAddresses`): the three levels and the output mode as the page found them, the bytes of the record's 0x2299, 0x229A, 0x229B and 0x2298 in that order
// (gp - 0x5A88 to gp - 0x5A85).
inline constexpr std::array<std::uint32_t, 1> kPoolAddresses = {0x334BE8};
enum PoolWord : std::size_t {
  kSaved,
};

}  // namespace sound_setup

}  // namespace kamata::ui::menu
