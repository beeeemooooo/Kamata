// The card menu's panel (`0x2AFEE0`): the title and its two lines, the full-screen fill, the file list (`0x2A9E50`) with the selected file's details, and the scene of the three save slots (`0x2AAA60`). The list and
// the scene are shared with the save step (kit/ext/card_menu.h). The layout of the game's other mode (`iGpffffa9f4` set: the player-two save, drawn with the 3D slot panels and `0x2B1368`) is not ported: the load
// mode never reaches it (docs/behaviour/menus/load_game.md).
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/load_game/load_game_internal.h"

namespace kamata::ui::menu::load_game {

namespace {

// ---- Sites (the trace's return addresses) ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// The panel `0x2AFEE0`.
constexpr Site kTitleColour = 0x2AFF50, kTitleText = 0x2AFF68, kLineColourA = 0x2AFF70, kLineColourB = 0x2AFF7C, kLineA = 0x2AFFA0, kLineColourC = 0x2AFFA8, kLineB = 0x2AFFCC, kFill = 0x2B001C, kSaveScreen = 0x2B0038;

// ---- The game's numbers --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kStackRect = 0x1FFFE40;   // the panel's own rectangle on its stack frame (the fill's first argument in the oracle: the stack pointer of `0x2AFEE0`)
constexpr std::uint32_t kTitleAddress = 0x32FCF8;
constexpr std::uint32_t kRectColour = 0x60010101;
constexpr int kColourText = 0xFB, kColourLine = 0xF3;

}  // namespace

// `0x2AFEE0(fill)`.
void drawPanel(MenuKit& kit, Local& local, bool fill) {
  if (local.header.count != 0 && local.header.result + 1 < 2) {
    kit.text(kTitleText, 0, 0xE, 0x27, exeText(kTitleAddress), kit.colour(kTitleColour, kColourText));
    const std::uint32_t a = kit.colour(kLineColourA, kColourLine);
    const std::uint32_t b = kit.colour(kLineColourB, kColourLine);
    gradientLine(kit, kLineA, 8, 0x37, 0xD2, 0x38, a, b, 0xFFFFFF);
    gradientLine(kit, kLineB, 0xD2, 0x37, 0x136, 0x38, kit.colour(kLineColourC, kColourLine), 0, 0xFFFFFF);
  }
  if (fill) kit.fill(kFill, kStackRect, 0, 0, 0x280, 0x1C0, kRectColour, 0xFFFFFF, 1);
  if (local.body == 1) {
    card::drawFileList(kit, local.header, local.directory, local.selected, local.ticks);
    card::saveSlotsScene(kit, kSaveScreen, local.header, local.directory, local.selected, local.ticks, local.angle);
  }
}

}  // namespace kamata::ui::menu::load_game
