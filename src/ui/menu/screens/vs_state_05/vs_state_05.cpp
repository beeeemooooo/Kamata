#include "ui/menu/screens/vs_state_05/vs_state_05.h"

namespace kamata::ui::menu {

MenuResult stepVsState05(MenuKit& kit, std::size_t row) {
  (void)kit;
  (void)row;
  return unportedScreen(2, 13, 5);
}

}  // namespace kamata::ui::menu
