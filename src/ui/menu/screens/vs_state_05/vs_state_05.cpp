#include "ui/menu/screens/vs_state_05/vs_state_05.h"

#include "ui/menu/screens/vs_entry/vs_player_state.h"

namespace kamata::ui::menu {

// 0x2B5000: `0x2B4458(0)`.
MenuResult stepVsState05(MenuKit& kit, std::size_t row) {
  (void)row;
  return vs_player_state::step(kit, kit::ext::vs::carPage, 0);
}

}  // namespace kamata::ui::menu
