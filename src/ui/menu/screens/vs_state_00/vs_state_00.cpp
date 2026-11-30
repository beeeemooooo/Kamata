#include "ui/menu/screens/vs_state_00/vs_state_00.h"

namespace kamata::ui::menu {

MenuResult stepVsState00(MenuKit& kit, std::size_t row) {
  (void)kit;
  (void)row;
  return unportedScreen(2, 13, 0);
}

}  // namespace kamata::ui::menu
