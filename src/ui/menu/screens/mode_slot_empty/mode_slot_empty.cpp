#include "ui/menu/screens/mode_slot_empty/mode_slot_empty.h"

#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu {

namespace {

// The tail of the dispatcher `0x24EF48` that screen 0x1E shares with the screens that have no case (0x250390 to 0x2503F8; the jal's address plus 8, from the disassembly: no walk reaches it).
constexpr Site kCancel = 0x2503A4, kEnterStatus = 0x2503D4, kText = 0x2503F4;
constexpr std::uint32_t kMessage = 0x333D38;       // the string naming the mode the game never finished
constexpr std::uint32_t kMessageColour = 0x80E0E0E0u;   // an immediate of the call: not the colour table's
constexpr std::uint32_t kLowestScreen = 3, kHighestScreen = 0xFE;

}  // namespace

// Screen 0x1E has no function: cancel leaves for the status report (the screen words 3 to 0xFD only), and the page shows the mode's name.
MenuResult stepModeSlotEmpty(MenuKit& kit, std::size_t row) {
  (void)row;   // no private state
  if (kit.listCancel(kCancel, 0) != 0) {
    const std::uint32_t screen = kit.word(word::kScreen);
    if (screen >= kLowestScreen && screen < kHighestScreen) kit.enterScreen(kEnterStatus, 0x14, 3, 1);
  }
  kit.text(kText, 5, 100, 0xB4, exeText(kMessage), kMessageColour);
  return MenuResult{};
}

}  // namespace kamata::ui::menu
