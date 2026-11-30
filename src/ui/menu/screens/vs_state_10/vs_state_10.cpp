#include "ui/menu/screens/vs_state_10/vs_state_10.h"

namespace kamata::ui::menu {

MenuResult stepVsState10(MenuKit& kit, std::size_t row) {
  (void)kit;
  (void)row;
  return unportedScreen(2, 13, 10);
}

}  // namespace kamata::ui::menu
