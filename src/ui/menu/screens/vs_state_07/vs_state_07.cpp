#include "ui/menu/screens/vs_state_07/vs_state_07.h"

#include "ui/menu/screens/vs_entry/vs_player_state.h"

namespace kamata::ui::menu {

// 0x2B6048: `0x2B5AF8(0)`.
MenuResult stepVsState07(MenuKit& kit, std::size_t row) {
  (void)row;
  return vs_player_state::step(kit, kit::ext::vs::gearboxPage, 0);
}

}  // namespace kamata::ui::menu
