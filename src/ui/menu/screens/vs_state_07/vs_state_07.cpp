#include "ui/menu/screens/vs_state_07/vs_state_07.h"

namespace kamata::ui::menu {

MenuResult stepVsState07(MenuKit& kit, std::size_t row) {
  (void)kit;
  (void)row;
  return unportedScreen(2, 13, 7);
}

}  // namespace kamata::ui::menu
