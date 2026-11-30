#include "ui/menu/screens/vs_state_13/vs_state_13.h"

namespace kamata::ui::menu {

MenuResult stepVsState13(MenuKit& kit, std::size_t row) {
  (void)kit;
  (void)row;
  return unportedScreen(2, 13, 13);
}

}  // namespace kamata::ui::menu
