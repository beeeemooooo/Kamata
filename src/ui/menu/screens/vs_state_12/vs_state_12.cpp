#include "ui/menu/screens/vs_state_12/vs_state_12.h"

#include "ui/menu/screens/vs_entry/vs_pool.h"

namespace kamata::ui::menu {

namespace vs = kit::ext::vs;

// 0x2B1D88: clears the card flow's player-2 word (`0x335064`) and answers 2, which the dispatcher turns into the machine word 2: the next tick leaves for the two-player race (`vs_entry`).
MenuResult stepVsState12(MenuKit& kit, std::size_t row) {
  (void)row;
  vs::frameWord(vs::poolOf(kit.state()), vs::frame_word::kCardPlayer) = 0;
  MenuResult result;
  result.code = vs::kRace;
  return result;
}

}  // namespace kamata::ui::menu
