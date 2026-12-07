// The card menu's panel (`0x2AFEE0`): in the load mode the title and its two lines, the full-screen fill, the file list (`0x2A9E50`) with the selected file's details, and the scene of the three save slots
// (`0x2AAA60`), the list and the scene shared with the save step (kit/ext/card_menu.h); in the other mode (`0x335064` set, the VS players' load) the VS slot panel's layout (card_load_panel.h).
#include "ui/menu/kit/ext/card_load_panel.h"

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::kit::ext::card_load {

namespace {

// ---- Sites (the trace's return addresses) ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// The panel `0x2AFEE0`.
constexpr Site kTitleColour = 0x2AFF50, kTitleText = 0x2AFF68, kLineColourA = 0x2AFF70, kLineColourB = 0x2AFF7C, kLineA = 0x2AFFA0, kLineColourC = 0x2AFFA8, kLineB = 0x2AFFCC, kFill = 0x2B001C, kSaveScreen = 0x2B0038;
// The other mode: the fill, the player's number (faded in), the line, "PLAYER" with the 3D digit (two fades), the panel sprite with its packet.
constexpr Site kFillOther = 0x2B00AC;
constexpr FadeSites kNumberFade{0x2B00D0, 0x2B00E4, 0x2B0104};
constexpr Site kNumberColour = 0x2B012C, kNumberText = 0x2B0144, kNumberRestore = 0x2B0150;
constexpr Site kRuleGauge = 0x2B0160, kRuleColourA = 0x2B0174, kRuleColourB = 0x2B0180, kRule = 0x2B01A4;
constexpr FadeSites kDigitFade{0x2B01CC, 0x2B01EC, 0x2B0204}, kPlayerFade{0x2B0210, 0x2B0224, 0x2B023C};
constexpr LabelDigitSites kPlayerDigit{0x2B024C, 0x2B0264, 0x2B02C0, 0x2B02E8};   // "PLAYER" and the digit: colour, text, back and front letters
constexpr Site kPlayerRestore = 0x2B02F4, kDigitRestore = 0x2B0300;
constexpr FadeSites kSpriteFade{0x2B030C, 0x2B031C, 0x2B033C};
constexpr Site kSpriteColour = 0x2B0344, kSprite = 0x2B0364, kSpritePacket = 0x2B036C, kSpriteRestore = 0x2B0378;

// ---- The game's numbers --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kStackRect = 0x1FFFE40;        // the panel's own rectangle on its stack frame (the fill's first argument in the oracle: the stack pointer of `0x2AFEE0`)
constexpr std::uint32_t kStackRectOther = 0x1FFFD70;   // the same under the VS machine's deeper calls (W80)
constexpr std::uint32_t kTitleAddress = 0x32FCF8;
constexpr std::uint32_t kRectColour = 0x60010101;
constexpr int kColourText = 0xFB, kColourLine = 0xF3, kColourNumber = 0xF8;
constexpr std::uint32_t kNumberFormat = 0x32FD20;                                 // "MEMORY CARD SLOT %d"
constexpr LabelDigitData kPlayerDigitData{0x334648, 0x333A24, 0x333A28};   // "PLAYER", the letters' scale (gp - 0x6C4C) and the front letter's x (gp - 0x6C48)
constexpr std::uint32_t kPanelCounterIn = 0x12;   // the counters' fades start past it

void drawLoadMode(MenuKit& kit, Local& local, bool fill) {
  const card::Header& header = local.header[local.port];
  if (header.count != 0 && header.result + 1 < 2) {
    kit.text(kTitleText, 0, 0xE, 0x27, exeText(kTitleAddress), kit.colour(kTitleColour, kColourText));
    const std::uint32_t a = kit.colour(kLineColourA, kColourLine);
    const std::uint32_t b = kit.colour(kLineColourB, kColourLine);
    gradientLine(kit, kLineA, 8, 0x37, 0xD2, 0x38, a, b, 0xFFFFFF);
    gradientLine(kit, kLineB, 0xD2, 0x37, 0x136, 0x38, kit.colour(kLineColourC, kColourLine), 0, 0xFFFFFF);
  }
  if (fill) kit.fill(kFill, kStackRect, 0, 0, 0x280, 0x1C0, kRectColour, 0xFFFFFF, 1);
  if (local.body == 1) {
    const std::int32_t selected = local.selected[local.port];
    card::drawFileList(kit, header, local.directory, selected, local.ticks, false);
    card::saveSlotsScene(kit, kSaveScreen, header, local.directory, selected, local.ticks, local.angle);
  }
}

// "PLAYER" and the player's digit in 3D letters, as the profile page draws them, faded in from the second counter.
void drawPlayer(MenuKit& kit, const Local& local) {
  const int ticks = static_cast<int>(local.panelB) - static_cast<int>(kPanelCounterIn);
  fadeIn(kit, kDigitFade, 3, kColourLine, ticks);
  fadeIn(kit, kPlayerFade, 5, kColourText, ticks);
  labelWithDigit(kit, kPlayerDigit, kPlayerDigitData, kColourText, static_cast<char>('1' + local.port));
  kit.colourRestore(kPlayerRestore, 5, kColourText);
  kit.colourRestore(kDigitRestore, 3, kColourLine);
}

void drawOtherMode(MenuKit& kit, Local& local, const Caller& caller, bool fill) {
  if (caller.titleStrip != nullptr) caller.titleStrip(kit);
  if (fill) kit.fill(kFillOther, kStackRectOther, 0, 0, 0x280, 0x1C0, kRectColour, 0xFFFFFF, 1);
  const int panelA = static_cast<int>(local.panelA);
  if (local.panelA > kPanelCounterIn) {
    fadeIn(kit, kNumberFade, 2, kColourNumber, panelA - static_cast<int>(kPanelCounterIn));
    const std::uint32_t number = u1b::bufferText(kit.context().frame, kNumberFormat, {u1b::FormatArg::number(static_cast<std::int32_t>(local.port) + 1)});
    kit.text(kNumberText, 1, 0x23, 0x45, number, kit.colour(kNumberColour, kColourNumber));
    kit.colourRestore(kNumberRestore, 2, kColourNumber);
  }
  const int width = static_cast<int>(kit.gauge(kRuleGauge, panelA, 0x12, 0x280));
  const std::uint32_t a = kit.colour(kRuleColourA, kColourLine);
  const std::uint32_t b = kit.colour(kRuleColourB, kColourLine);
  gradientLine(kit, kRule, 0, 0x58, width, 0x58, a, b, 0xFFFFFF);
  if (local.body != 1) return;
  if (local.panelB > kPanelCounterIn) drawPlayer(kit, local);
  fadeIn(kit, kSpriteFade, 4, kColourText, static_cast<int>(local.panelB));
  kit.sprite(kSprite, 0xD2, -0x1C, 0, 0xFFFFFF, 1, kit.colour(kSpriteColour, kColourText));
  kit.directPacket(kSpritePacket, 0x258350, {0x14, 0, 0, 0});
  kit.colourRestore(kSpriteRestore, 4, kColourText);
  card::drawFileList(kit, local.header[local.port], local.directory, local.selected[local.port], local.ticks, true);
}

}  // namespace

// `0x2AFEE0(fill)`.
void drawPanel(MenuKit& kit, Local& local, const Caller& caller, bool fill) {
  if (local.otherMode == 0) drawLoadMode(kit, local, fill);
  else drawOtherMode(kit, local, caller, fill);
}

}  // namespace kamata::ui::menu::kit::ext::card_load
