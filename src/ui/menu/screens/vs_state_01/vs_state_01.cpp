#include "ui/menu/screens/vs_state_01/vs_state_01.h"

namespace kamata::ui::menu {

MenuResult stepVsState01(MenuKit& kit, std::size_t row) {
  (void)kit;
  (void)row;
  return unportedScreen(2, 13, 1);
}

}  // namespace kamata::ui::menu
