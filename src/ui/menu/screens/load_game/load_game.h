#pragma once
// Screen 0C, the card menu in its load mode (docs/behaviour/menus/load_game.md): the game's `0x2B03A8(0)`, a 14-state machine the save screens share. The card library under it is not ported: `kit::ext::card`
// models its wrappers over `career::SaveStore` (decision 8 of the K8 plan).
#include <cstddef>

#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepLoadGame(MenuKit& kit, std::size_t row);

namespace load_game {
// The index in `MenuState::outside` of the card UI's layout block (`*0x1E3071C`, the block `0x250848` is given in the machine's first state): an input the host or the test module writes before each tick, as the
// status report's layout blocks. Taken by this screen (the free indices are 41 to 47).
inline constexpr std::size_t kOutsideLayout = outside_word::kLayoutCard;   // 41, named in the kit by K8 U3a
}  // namespace load_game

}  // namespace kamata::ui::menu
