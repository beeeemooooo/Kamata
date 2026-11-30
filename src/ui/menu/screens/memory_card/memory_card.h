#pragma once
// Screen 19, the memory card's save step (docs/behaviour/menus/memory_card.md): the game's `0x2ADFD8`, a machine of 21 states with globals of its own, run by the name entry's state 6 after "SAVE GAME DATA?" YES
// (`runSaveStep`) and by the dispatcher's screen 0x19 (`stepMemoryCard`: the mode carousel's card item and the race's results; on the step's 1 or 2 the status report or the carousel follows). The card library
// under it is modelled over `career::SaveStore` (kit/ext/card_library.h).
#include <cstddef>
#include <cstdint>

#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepMemoryCard(MenuKit& kit, std::size_t row);

// One tick of `0x2ADFD8` on the memory card screen's pool. `result` is the game's return value (0 stay, 1 the career was saved and "SAVE COMPLETE." was confirmed, 2 left without saving); `unported` says a branch
// that is not ported was reached (nothing else is meaningful then) and `state` is the machine's state at that moment.
struct SaveStepTick {
  int result = 0;
  bool unported = false;
  std::uint32_t state = 0;
};
SaveStepTick runSaveStep(MenuKit& kit);

}  // namespace kamata::ui::menu
