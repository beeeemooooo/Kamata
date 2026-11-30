#include "ui/menu/screens/vs_state_12/vs_state_12.h"

namespace kamata::ui::menu {

MenuResult stepVsState12(MenuKit& kit, std::size_t row) {
  (void)kit;
  (void)row;
  return unportedScreen(2, 13, 12);
}

}  // namespace kamata::ui::menu
