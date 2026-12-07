#include "ui/menu/screens/vs_state_10/vs_state_10.h"

#include "ui/menu/screens/vs_entry/vs_player_state.h"

namespace kamata::ui::menu {

// 0x2B5AD8: `0x2B5040(1)`.
MenuResult stepVsState10(MenuKit& kit, std::size_t row) {
  (void)row;
  return vs_player_state::step(kit, kit::ext::vs::enginePage, 1);
}

}  // namespace kamata::ui::menu
