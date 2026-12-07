#include "ui/menu/screens/vs_state_09/vs_state_09.h"

#include "ui/menu/screens/vs_entry/vs_player_state.h"

namespace kamata::ui::menu {

// 0x2B5020: `0x2B4458(1)`.
MenuResult stepVsState09(MenuKit& kit, std::size_t row) {
  (void)row;
  return vs_player_state::step(kit, kit::ext::vs::carPage, 1);
}

}  // namespace kamata::ui::menu
