#pragma once
// Screen R1, results: Grand Prix round (next round, quit gp) (docs/behaviour/menus/results_gp_round.md): the game's `0x26B3B0`, the page the results' state machine (R2, `0x26C030`) draws every tick: the class line, the
// choice list (NEXT or RETRY, REPLAY, QUIT GP, or YES and NO), the place in 3D letters, the lap rows and the total. A race-side screen: stepped by the race's screen in `host` through R0 (`0x274018`). Walks W9, W9c and W16 (three real laps).
#include <array>

#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

// One tick of the page, called by R2. 0, or the reason a branch not walked was reached (nothing proved there; the page drew nothing): the caller returns `Unported` with the reason as its prelude word.
// Reason 3 (the lap rows) is no longer returned: the rows are ported and walked (K8 R8, W16); the number stays retired so that a logged reason keeps its meaning.
inline constexpr int kNotWalkedOverMenus = 2, kNotWalkedFinished = 4;   // (1 stood for the standings' pages and stays retired)

// (The pieces the other modes' result pages share, `classBox`, `choiceList`, `resultsBackdrop` and `confirmBox`, are `kit/ext/results_pieces.h`'s.)
int drawResultsRound(MenuKit& kit);

MenuResult stepResultsGpRound(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
