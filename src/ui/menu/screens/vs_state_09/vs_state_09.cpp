#include "ui/menu/screens/vs_state_09/vs_state_09.h"

namespace kamata::ui::menu {

MenuResult stepVsState09(MenuKit& kit, std::size_t row) {
  (void)kit;
  (void)row;
  return unportedScreen(2, 13, 9);
}

}  // namespace kamata::ui::menu
