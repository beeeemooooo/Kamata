#pragma once
// Screen R1, results: Grand Prix round (next round, quit gp) (docs/behaviour/menus/results_gp_round.md): the game's `0x26B3B0`, the page the results' state machine (R2, `0x26C030`) draws every tick: the class line, the
// choice list (NEXT or RETRY, REPLAY, QUIT GP, or YES and NO), the place in 3D letters, the lap rows and the total. A race-side screen: stepped by the race's screen in `host` through R0 (`0x274018`). Walks W9, W9c and W16 (three real laps).
#include <array>

#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

// One tick of the page, called by R2. 0, or the reason a branch not walked was reached (nothing proved there; the page drew nothing): the caller returns `Unported` with the reason as its prelude word.
// Reason 3 (the lap rows) is no longer returned: the rows are ported and walked (K8 R8, W16); the number stays retired so that a logged reason keeps its meaning.
inline constexpr int kNotWalkedOverMenus = 2, kNotWalkedFinished = 4;   // (1 stood for the standings' pages and stays retired)

// `0x26AE20(1)`, the YES / NO confirm, shared by the race-side results (the Grand Prix's, the Free Run's, the Time Attack's): the question, YES and NO with the cursor on the choice (the selection word picks it), the scan
// lines and the wash over the page. `tailSite` is the return address of the caller's call (the function ends in a tail call).
void confirmBox(MenuKit& kit, Site tailSite);
int drawResultsRound(MenuKit& kit);

// The pieces the other modes' result pages share (K8 U6): `0x26A990(1, class)`, the class line in its box, and `0x26AAC0(ids, texts)`, the choice list with its cursor (ids: the selection values, -1 for an item that
// cannot be picked; texts: the text words). The box's last line is drawn from the caller's code: `lineSite` is the call's site there (the Grand Prix round's is 0x26B684, the Free Run's 0x2707AC; every caller names its own).
void classBox(MenuKit& kit, std::int32_t classWord, Site lineSite);
void choiceList(MenuKit& kit, const std::array<std::int32_t, 4>& ids, const std::array<std::uint32_t, 4>& texts);
// `0x277860(course, -1, -1, -1, -1)`: the scan lines over the page, the course's picture and the wash (the results' backdrop).
void resultsBackdrop(MenuKit& kit, std::int32_t course);

MenuResult stepResultsGpRound(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
