#include "ui/menu/screens/vs_state_08/vs_state_08.h"

namespace kamata::ui::menu {

MenuResult stepVsState08(MenuKit& kit, std::size_t row) {
  (void)kit;
  (void)row;
  return unportedScreen(2, 13, 8);
}

}  // namespace kamata::ui::menu
