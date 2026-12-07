#include "ui/menu/screens/vs_state_04/vs_state_04.h"

#include "ui/menu/screens/vs_entry/vs_player_state.h"

namespace kamata::ui::menu {

// 0x2B4330: `0x2B4248(0)`.
MenuResult stepVsState04(MenuKit& kit, std::size_t row) {
  (void)row;
  return vs_player_state::profileStep(kit, 0, 4);
}

}  // namespace kamata::ui::menu
