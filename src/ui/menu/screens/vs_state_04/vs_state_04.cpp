#include "ui/menu/screens/vs_state_04/vs_state_04.h"

namespace kamata::ui::menu {

MenuResult stepVsState04(MenuKit& kit, std::size_t row) {
  (void)kit;
  (void)row;
  return unportedScreen(2, 13, 4);
}

}  // namespace kamata::ui::menu
