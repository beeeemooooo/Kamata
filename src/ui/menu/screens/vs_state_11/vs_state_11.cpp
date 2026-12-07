#include "ui/menu/screens/vs_state_11/vs_state_11.h"

#include "ui/menu/screens/vs_entry/vs_player_state.h"

namespace kamata::ui::menu {

// 0x2B6068: `0x2B5AF8(1)`.
MenuResult stepVsState11(MenuKit& kit, std::size_t row) {
  (void)row;
  return vs_player_state::step(kit, kit::ext::vs::gearboxPage, 1);
}

}  // namespace kamata::ui::menu
