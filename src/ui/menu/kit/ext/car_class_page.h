#pragma once
// The car class page (K8 G1, docs/behaviour/menus/garage.md 3): the choice `0x280CC8(count)` and its drawing `0x280920(count)`, "SELECT Car Class" with STANDARD, EXTRA (and DUEL) and the class's car picture sliding in.
// The garage's state 1 calls both; the ledger lists them under the course select's pieces (S-COURSE), so they are kit functions any screen of those can call. Free functions over `MenuKit&` in `kit::ext::car_class`.
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::car_class {

// `0x280CC8(count)`: one tick of the choice. The hint set (0xB for no class, else 2), the entering fade, the vertical cursor over `count` classes, the decision (the record prefix's class halfword `0x1E2D14C` takes the
// selection, the state word moves on by one) and the cancel (the state word moves back by one). Every leaving waits for the leaving fade. Reads and writes the block's words.
void choose(MenuKit& kit, int count);

// `0x280920(count)`: the page. The counter `0x1E3081C` moves on by one, then the title, the `count` class names (the selected one in colour 0xF8), the cursor, the label strip that grows with the counter, the
// selected class's car picture sliding in from the right and the last one's sliding out, and the tiled backdrop `0x290350`.
void draw(MenuKit& kit, int count);

}  // namespace kamata::ui::menu::kit::ext::car_class
