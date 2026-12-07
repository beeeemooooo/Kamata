#include "ui/menu/screens/vs_state_08/vs_state_08.h"

#include "ui/menu/screens/vs_entry/vs_player_state.h"

namespace kamata::ui::menu {

// 0x2B4350: `0x2B4248(1)`.
MenuResult stepVsState08(MenuKit& kit, std::size_t row) {
  (void)row;
  return vs_player_state::profileStep(kit, 1, 8);
}

}  // namespace kamata::ui::menu
