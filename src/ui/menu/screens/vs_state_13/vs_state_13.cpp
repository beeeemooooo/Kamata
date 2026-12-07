#include "ui/menu/screens/vs_state_13/vs_state_13.h"

#include "ui/menu/screens/vs_entry/vs_pool.h"

namespace kamata::ui::menu {

namespace vs = kit::ext::vs;

// 0x2B1D98: clears the card flow's player-2 word (`0x335064`) and answers 3, which the dispatcher turns into the machine word 3: the next tick leaves for the main menu (`vs_entry`).
MenuResult stepVsState13(MenuKit& kit, std::size_t row) {
  (void)row;
  vs::frameWord(vs::poolOf(kit.state()), vs::frame_word::kCardPlayer) = 0;
  MenuResult result;
  result.code = vs::kMainMenu;
  return result;
}

}  // namespace kamata::ui::menu
