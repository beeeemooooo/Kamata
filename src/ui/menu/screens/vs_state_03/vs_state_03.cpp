#include "ui/menu/screens/vs_state_03/vs_state_03.h"

namespace kamata::ui::menu {

MenuResult stepVsState03(MenuKit& kit, std::size_t row) {
  (void)kit;
  (void)row;
  return unportedScreen(2, 13, 3);
}

}  // namespace kamata::ui::menu
