#include "ui/menu/screens/status_report/status_report.h"

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/status_report/status_flow.h"

namespace kamata::ui::menu {

namespace {

namespace u1b = kit::ext::u1b;

// ---- Sites (the jal's address plus 8, read from the disassembly; the ones the walk reaches are proved) -------------------------------------------------------------------------------------------------------------
// State 10 (0x24FEE0 to 0x24FF6C, inside the dispatcher).
constexpr Site kLeaveHint = 0x24FEF0, kLeaveFade = 0x24FF1C, kLeaveEnter = 0x24FF30, kLeaveCue = 0x24FF5C;
// 0x24D978, the letter page.
constexpr Site kPageColourA = 0x24D9D4, kPageColourB = 0x24D9E0, kPageColourC = 0x24D9EC;
constexpr Site kPageSave1 = 0x24D9FC, kPageGauge1 = 0x24DA10, kPageFade1 = 0x24DA28, kPageColour1 = 0x24DA30, kPageSprite1 = 0x24DA50, kPagePacket = 0x24DA58, kPageRestore1 = 0x24DA64;
constexpr Site kPageSave0 = 0x24DA70, kPageGauge2 = 0x24DA84, kPageFade2 = 0x24DA9C, kPageLineColour[4] = {0x24DAA4, 0x24DAB0, 0x24DADC, 0x24DAE8}, kPageLine[2] = {0x24DAD4, 0x24DB0C}, kPageRestore0 = 0x24DB18;
constexpr Site kWidth[3] = {0x24DB3C, 0x24DBA0, 0x24DC04}, kLineGauge[3] = {0x24DB60, 0x24DBC4, 0x24DC28}, kLineText[3] = {0x24DB84, 0x24DBE8, 0x24DC4C};
constexpr Site kRevealGauge = 0x24DC64, kRevealSprite = 0x24DC90;
constexpr Site kSlideSpriteA = 0x24DCC8, kSlideGaugeA = 0x24DCDC, kSlideSpriteB = 0x24DD08, kSlideSpriteC = 0x24DD28, kSlideGaugeB = 0x24DD3C, kSlideSpriteD = 0x24DD68;
constexpr Site kBarGauge = 0x24DD84, kBarSprite = 0x24DDB0;
constexpr Site kEndGauge = 0x24DDD0, kEndSprite[4] = {0x24DDFC, 0x24DE20, 0x24DE40, 0x24DE60};

// ---- The game's numbers -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kLineTexts[3] = {0x32AE80, 0x32AED0, 0x32AF10};   // the three lines of the notice (strings of the executable, copied into the text buffer by the game's sprintf)
constexpr int kLineY[3] = {0xD0, 0xDC, 0xE8};
constexpr int kLineStart[3] = {0xFA, 0x118, 0x136};                       // the counter at which each line starts to appear
constexpr int kFontNotice = 5, kColourNotice = 0xFB, kColourBand = 0xF3;
constexpr int kStateLeave = 10;
constexpr std::uint32_t kTextIdPage = 0x10, kHintSetStatus = 0xB;
constexpr int kNextScreen = 0x15, kNextPrelude = 4;

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }
std::uint32_t asWord(int v) { return static_cast<std::uint32_t>(v); }

// `0x2D2C40` of the float `127 - gauge`: the game's float-to-integer (truncating, the small values of a gauge never saturate), read as a signed byte by its callers.
int fadeAmount(float gaugeValue) { return static_cast<int>(127.0f - gaugeValue); }
// The colour word of a page sprite: an alpha from the gauge added to a table colour whose top bit the game flips (it adds 0x80000000).
std::uint32_t withAlpha(int alpha, std::uint32_t flipped) { return (asWord(alpha) << 24) + flipped; }

// 0x24D978: the letter page of state 10 (and of the states that end in it): the band, the three lines of the notice, the corner pictures and the backdrop. Everything is a function of the counter.
void drawLetterPage(MenuKit& kit) {
  kit.word(word::kTextId) = kTextIdPage;
  std::uint32_t& counter = kit.word(word::kCounter);
  ++counter;
  const int step = asInt(counter);
  const std::uint32_t colourA = kit.colour(kPageColourA, 0x99);
  const std::uint32_t colourB = kit.colour(kPageColourB, 0x9A);
  const std::uint32_t colourC = kit.colour(kPageColourC, 0x9B);
  const std::uint32_t flippedA = colourA + 0x80000000u, flippedB = colourB + 0x80000000u, flippedC = colourC + 0x80000000u;

  kit.colourSave(kPageSave1, 1, kColourNotice);
  float level = kit.gauge(kPageGauge1, step - 0xD2, 0x3C, 0x7F);
  kit.colourFade(kPageFade1, kColourNotice, fadeAmount(level));
  kit.sprite(kPageSprite1, 0xDA, 0xAD, 0xA4, 0xFFFFFF, 1, kit.colour(kPageColour1, kColourNotice));
  kit.directPacket(kPagePacket, 0x258350, {4, 0, 0, 0});   // `0x258350(4)`: writes a packet through the unlogged `0x21F980`
  kit.colourRestore(kPageRestore1, 1, kColourNotice);

  kit.colourSave(kPageSave0, 0, kColourBand);
  level = kit.gauge(kPageGauge2, step - 0xB4, 0x3C, 0x7F);
  kit.colourFade(kPageFade2, kColourBand, fadeAmount(level));
  for (int line = 0; line < 2; ++line) {
    const std::uint32_t a = kit.colour(kPageLineColour[line * 2], kColourBand);
    const std::uint32_t b = kit.colour(kPageLineColour[line * 2 + 1], kColourBand);
    gradientLine(kit, kPageLine[line], 0, line == 0 ? 200 : 0xCA, 0x280, line == 0 ? 200 : 0xCA, a, b, 0xFFFFFF);
  }
  kit.colourRestore(kPageRestore0, 0, kColourBand);

  for (int line = 0; line < 3; ++line) {
    const std::uint32_t text = u1b::bufferText(kit.context().frame, kLineTexts[line]);
    const int width = kit.textWidth(kWidth[line], kFontNotice, text);
    level = kit.gauge(kLineGauge[line], step - kLineStart[line], 0x1E, 0x7F);
    kit.textFaded(kLineText[line], kFontNotice, 0x140 - width / 2, kLineY[line], text, kColourNotice, fadeAmount(level));
  }

  if (step < 0x3C) {
    level = kit.gauge(kRevealGauge, step, 0x3C, 0x7F);
    kit.sprite(kRevealSprite, 0x68, 0, 0x14, 0xFFFFFF, 1, withAlpha(static_cast<int>(level), flippedA));
  }
  if (asWord(step - 0x3C) < 0x3C) {
    kit.sprite(kSlideSpriteA, 0x67, 0, 0x14, 0xFFFFFF, 1, colourA);
    level = kit.gauge(kSlideGaugeA, step - 0x3C, 0x3C, 0x7F);
    kit.sprite(kSlideSpriteB, 0x68, 0, 0x14, 0xFFFFFF, 1, withAlpha(static_cast<int>(level), flippedB));
    kit.sprite(kSlideSpriteC, 0x68, 0, 0x14, 0xFFFFFF, 1, colourA);
    level = kit.gauge(kSlideGaugeB, step - 0x3C, 0x3C, 0x7F);
    kit.sprite(kSlideSpriteD, 0x6A, 0, 0x14, 0xFFFFFF, 1, withAlpha(static_cast<int>(level), flippedB));
  }
  if (asWord(step - 0x1E) < 0x5A) {
    level = kit.gauge(kBarGauge, step - 0x1E, 0x5A, 0x7F);
    kit.sprite(kBarSprite, 0x69, 0, 0x14, 0xFFFFFF, 1, withAlpha(static_cast<int>(level), flippedC));
  }
  if (step > 0x77) {
    level = kit.gauge(kEndGauge, step - 0x96, 0x3C, 0x5F);
    const int alpha = fadeAmount(level);
    kit.sprite(kEndSprite[0], 0x67, 0, 0x14, 0xFFFFFF, 1, withAlpha(alpha, flippedA));
    kit.sprite(kEndSprite[1], 0x68, 0, 0x14, 0xFFFFFF, 1, withAlpha(alpha, flippedB));
    kit.sprite(kEndSprite[2], 0x69, 0, 0x14, 0xFFFFFF, 1, withAlpha(alpha, flippedC));
    kit.sprite(kEndSprite[3], 0x6A, 0, 0x14, 0xFFFFFF, 1, withAlpha(alpha, flippedB));
  }
  kit.tiledBackdrop();
}

// State 10 (0x24FEE0): the leaving fade. A press of the decision button (or the fade already running) steps the fade; when it ends the next screen is entered with the prelude of both strips. The car's turntable is
// not drawn in this state; `0x2225B0`, which the game calls on leaving, resets the turntable's car handles through unlogged library calls and changes none of the menu's words.
void stateLeave(MenuKit& kit) {
  hintSet(kit, kLeaveHint, kHintSetStatus);
  std::uint32_t& sub = kit.word(word::kSubMode);
  if (sub == 2 || (sub == 0 && kit.pads().pad[0].decision != 0)) {
    if (!kit.fadeOutStep(kLeaveFade)) {
      if (sub != 2) kit.sound(kLeaveCue, SoundFn::Cue, {10, 0xFFFF, 3});
      sub = 2;
    } else {
      kit.enterScreen(kLeaveEnter, kNextScreen, -1, 1);
      kit.word(word::kPrelude) = kNextPrelude;
    }
  }
  drawLetterPage(kit);
}

}  // namespace

MenuResult stepStatusReport(MenuKit& kit, std::size_t row) {
  switch (asInt(kit.word(word::kState))) {
    case kStateLeave:
      stateLeave(kit);
      return MenuResult{};
    default:
      return stepStatusStates(kit, row);   // states 0 to 9: written, not proved (W1 enters at state 10)
  }
}

}  // namespace kamata::ui::menu
