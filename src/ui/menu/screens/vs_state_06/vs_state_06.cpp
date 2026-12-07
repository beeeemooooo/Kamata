#include "ui/menu/screens/vs_state_06/vs_state_06.h"

#include "ui/menu/screens/vs_entry/vs_player_state.h"

namespace kamata::ui::menu {

// 0x2B5AB8: `0x2B5040(0)`.
MenuResult stepVsState06(MenuKit& kit, std::size_t row) {
  (void)row;
  return vs_player_state::step(kit, kit::ext::vs::enginePage, 0);
}

}  // namespace kamata::ui::menu
