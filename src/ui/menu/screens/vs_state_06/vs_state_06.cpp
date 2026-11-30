#include "ui/menu/screens/vs_state_06/vs_state_06.h"

namespace kamata::ui::menu {

MenuResult stepVsState06(MenuKit& kit, std::size_t row) {
  (void)kit;
  (void)row;
  return unportedScreen(2, 13, 6);
}

}  // namespace kamata::ui::menu
