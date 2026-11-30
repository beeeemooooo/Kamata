#include "ui/menu/screens/vs_state_02/vs_state_02.h"

namespace kamata::ui::menu {

MenuResult stepVsState02(MenuKit& kit, std::size_t row) {
  (void)kit;
  (void)row;
  return unportedScreen(2, 13, 2);
}

}  // namespace kamata::ui::menu
