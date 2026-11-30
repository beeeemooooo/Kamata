#include "ui/menu/screens/vs_state_11/vs_state_11.h"

namespace kamata::ui::menu {

MenuResult stepVsState11(MenuKit& kit, std::size_t row) {
  (void)kit;
  (void)row;
  return unportedScreen(2, 13, 11);
}

}  // namespace kamata::ui::menu
