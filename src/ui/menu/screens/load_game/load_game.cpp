#include "ui/menu/screens/load_game/load_game.h"

#include "ui/menu/kit/ext/card_load.h"
#include "ui/menu/kit/ext/prelude.h"

namespace kamata::ui::menu {

namespace {

using kit::ext::card_load::Local;

// ---- Sites (the trace's return addresses) ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// The dispatcher's inline range for screen 0C (`0x24F280` to `0x24F330`).
constexpr Site kEnterStatus = 0x24F2A8, kLayoutStatus = 0x24F2B4;
constexpr Site kEnterMainMenu = 0x24F300, kLayoutMainMenu = 0x24F310;   // result 2 (cancelled): back to the main menu

// ---- The game's numbers --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kScreenStatusReport = 0x14, kGroupStatusReport = 3;
constexpr int kScreenMainMenu = 4, kGroupMenus = 2;

// A branch of the game's code that is not ported (an error of the card, the questions, the other mode): the machine says so instead of drawing something else.
MenuResult notPorted(const Local& local) { return unportedScreen(2, 12, local.state); }

}  // namespace

// The machine `0x2B03A8(0)` (kit/ext/card_load.h) on this row's pool, then the dispatcher's inline range for its answer.
MenuResult stepLoadGame(MenuKit& kit, std::size_t row) {
  Local local = readPool<Local>(kit.state(), row);
  bool unported = false;
  const int result = kit::ext::card_load::machine(kit, local, kit::ext::card_load::Caller{}, unported);   // slot 0: the load mode
  if (unported) {
    writePool(kit.state(), row, local);
    return notPorted(local);
  }
  if (result == 1) {   // the dispatcher's inline range: the status report is entered, with its layout block
    kit.enterScreen(kEnterStatus, kScreenStatusReport, kGroupStatusReport, 1);
    kit.layoutBlock(kLayoutStatus, kit.state().outside[outside_word::kLayoutIntro]);
    kit.word(word::kPrelude) = kPreludeHelpStrip;
    // (the game also stores the entry's difficulty for the race set-up and applies the record's options: unlogged words and calls outside the menu block)
  } else if (result == 2) {   // cancelled (state 0xB): the main menu, its cursor on LOAD when the record has an entry
    kit.enterScreen(kEnterMainMenu, kScreenMainMenu, kGroupMenus, 1);
    kit.word(word::kPrelude) = kPreludeNone;
    kit.layoutBlock(kLayoutMainMenu, kit.state().outside[outside_word::kLayoutPage]);
    kit.word(word::kSelV) = entryExists(kit.record()) ? 1u : 0u;
  }
  writePool(kit.state(), row, local);
  return MenuResult{};
}

}  // namespace kamata::ui::menu
