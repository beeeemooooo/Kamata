#include "ui/menu/screens/vs_entry/vs_entry.h"

namespace kamata::ui::menu {

MenuResult stepVsEntry(MenuKit& kit, std::size_t row) {
  (void)kit;
  (void)row;
  return unportedScreen(2, 13, 0);
}

}  // namespace kamata::ui::menu
