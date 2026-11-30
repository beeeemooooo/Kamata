#pragma once
// Screen S-CLASS, the class and round of the Grand Prix runner (docs/behaviour/menus/select_class_round.md): the runner's states 0 and 1, `0x265850` (the fades and the hand-over) and `0x262558` (the screen).
// The runner owns the state word and calls `enterSelectClassRound` when it enters state 1, then `stepSelectClassRound` each tick; the screen says it is finished through `selectClassRoundResult`, and the
// runner moves its state word on.
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

// What the screen hands to the runner when its fade out ends (the loading block's words the game's `0x265850` writes at that moment).
struct SelectClassRoundResult {
  bool finished = false;
  std::uint32_t course = 0;       // 0x1DBFCF8
  std::uint32_t timeOfDay = 0;    // 0x1DBFCFC
  std::uint32_t reverse = 0;      // 0x1DBFCF0
};

// Clears the screen's own state (the pool).
void enterSelectClassRound(MenuKit& kit, std::size_t row);

SelectClassRoundResult selectClassRoundResult(const MenuState& state, std::size_t row);

// The registry's step: one tick (the fade in, the fade out and hand-over, then the screen).
MenuResult stepSelectClassRound(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
