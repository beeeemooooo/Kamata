#include "ui/menu/screens/vs_state_03/vs_state_03.h"

#include <algorithm>

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/ext/vs_names.h"
#include "ui/menu/kit/ext/vs_panel.h"
#include "ui/menu/screens/vs_entry/vs_pool.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu {

namespace vs = kit::ext::vs;
namespace u1b = kit::ext::u1b;

namespace {

// ---- The sites (the disassembly of `0x2B2E30`; the trace's `ra` of probe p5 for the shared parts) --------------------------------------------------------------------------------------------------------------
constexpr Site kRowNav = 0x2B2F68, kRulesNavA = 0x2B2FF8, kRulesNavB = 0x2B308C, kRulesNavC = 0x2B312C;   // the row list; the first row's opponents (0x2B2FF8) and laps (0x2B308C), the second row's choice (0x2B312C)
constexpr Site kConfirm = 0x2B31A4, kCancel = 0x2B31EC;
constexpr Site kRowSave = 0x2B32D0, kRowGauge = 0x2B32E4, kRowFade = 0x2B32FC, kRowColour = 0x2B3318, kRowText = 0x2B3330, kRowRestore = 0x2B333C, kRowWidth = 0x2B3354;
constexpr Site kBarSave = 0x2B3374, kBarGaugeA = 0x2B3384, kBarFade = 0x2B339C, kBarGaugeB = 0x2B33AC, kBarColourA = 0x2B33C0, kBarWidth = 0x2B33DC, kBarColourB = 0x2B33E4, kBarSprite = 0x2B3404, kBarRestore = 0x2B3410;
constexpr Site kMarkColour = 0x2B3418, kMarkSprite = 0x2B3438;
constexpr Site kValueSave = 0x2B346C, kValueGauge = 0x2B3484, kValueFade = 0x2B34A4;
constexpr Site kValueAWidth = 0x2B351C, kValueAColour = 0x2B3534, kValueAText = 0x2B354C, kValueBWidth = 0x2B357C, kValueBColour = 0x2B3594, kValueBText = 0x2B35AC, kValueRestore = 0x2B35C8;
constexpr vs::ArrowSites kArrows{0x2B3604, 0x2B3620, 0x2B3648, 0x2B3660};

// ---- The game's numbers ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kCourseNames = 0x305268, kCourseNameBytes = 0x24, kSubText = 0x334730;   // the course names (36 bytes a name) and the sub title
constexpr std::uint32_t kRowTable = 0x314320, kClassRow = 0x31432C, kStandardTable = 0x314310, kChoiceTexts = 0x334708, kRowYs = 0x334758;
constexpr std::uint32_t kFormatText = 0x334760, kFormatNumber = 0x334768;
constexpr std::uint32_t kStepStart = 0, kStepRules = 1, kStepNext = 3, kStepBack = 4;
constexpr std::uint32_t kNextPlayers = 4, kPrevCourse = 2;
constexpr int kRows = 3, kFadeSteps = 0x12, kCounterMax = 0x36, kListStart = 0x24;

int halfOf(const vs::Pool& pool, std::uint32_t address) { return vs::signedHalfAt(pool, address); }
int signedByte(const vs::Pool& pool, std::uint32_t address) { return vs::signedByteAt(pool, address); }

// The page's words (gp - 0x5F80 to gp - 0x5F70): the laps, the second row's choice, the class rule's choice, the row and the counter of the row's bar.
struct Words {
  std::int32_t& laps;
  std::int32_t& choice;
  std::int32_t& opponent;
  std::int32_t& row;
  std::int32_t& counter;
};
Words wordsOf(vs::Pool& pool) {
  const auto at = [&](std::size_t index) -> std::int32_t& { return reinterpret_cast<std::int32_t&>(vs::frameWord(pool, index)); };
  return {at(vs::frame_word::kLaps), at(vs::frame_word::kSecondChoice), at(vs::frame_word::kClass), at(vs::frame_word::kRow), at(vs::frame_word::kPage)};
}

// A choice of `count` values moved by the pad's left and right (`0x24D460(3, 1, 0, 0)` with the selection word preset to 1): the value wraps from `first` to `first + count - 1`.
void chooseValue(MenuKit& kit, vs::Pool& pool, Site site, std::int32_t& value, std::int32_t first, std::int32_t last) {
  kit.word(word::kSelH) = 1;
  if (!kit.listNav(site, 3, 1, 0, 0)) return;
  if (kit.word(word::kSelH) == 0) {
    vs::lightArrow(pool, true);
    if (--value < first) value = last;
  } else if (kit.word(word::kSelH) == 2) {
    vs::lightArrow(pool, false);
    if (++value > last) value = first;
  }
}

// The step 1 of the page: the row list and the row's own choice.
void runRows(MenuKit& kit, vs::Pool& pool, Words& w) {
  if (kit.listNav(kRowNav, 3, 0, 0, 0)) {
    vs::setByte(pool, vs::kArrowTimerLeft, 0);
    w.counter = 0;
    w.row = static_cast<std::int32_t>(kit.word(word::kSelV));
    vs::setByte(pool, vs::kArrowTimerRight, 0);
    return;
  }
  if (w.row == 1) {
    vs::setByte(pool, vs::kBackdrop, static_cast<std::uint8_t>(vs::kBackdropChoiceBase - w.choice));
    vs::setByte(pool, vs::kStripSet, 0x11);
    chooseValue(kit, pool, kRulesNavC, w.choice, 0, 1);
  } else if (w.row == 0) {
    vs::setByte(pool, vs::kStripSet, 0x11);
    if (vs::classRules(pool)) {
      vs::setByte(pool, vs::kBackdrop, static_cast<std::uint8_t>(w.opponent + vs::kBackdropOpponentFirst));
      chooseValue(kit, pool, kRulesNavA, w.opponent, 0, 2);
    } else {
      vs::setByte(pool, vs::kBackdrop, vs::kBackdropLaps);
      chooseValue(kit, pool, kRulesNavB, w.laps, 1, 9);
    }
  } else if (w.row == 2) {
    vs::setByte(pool, vs::kBackdrop, vs::kBackdropConfirm);
    vs::setByte(pool, vs::kStripSet, 10);
    if (kit.listConfirm(kConfirm, 0) != 0) {
      if (vs::classRules(pool)) {
        vs::setByte(pool, vs::kClassOpponent, static_cast<std::uint8_t>(w.opponent));
        vs::setByte(pool, vs::kClassChoice, static_cast<std::uint8_t>(w.choice));
      } else {
        vs::setByte(pool, vs::kPlainLaps, static_cast<std::uint8_t>(w.laps));
        vs::setByte(pool, vs::kPlainChoice, static_cast<std::uint8_t>(w.choice));
      }
      vs::setByte(pool, vs::kStep, kStepNext);
    }
  }
  if (kit.listCancel(kCancel, 0) != 0) vs::setByte(pool, vs::kStep, kStepBack);
}

// The set-up of the page (step 0): the choices from the machine's rules.
void setUp(MenuKit& kit, vs::Pool& pool, Words& w) {
  if (vs::classRules(pool)) w.laps = signedByte(pool, vs::kClassCourse) % 7 == 6 ? 10 : 3;
  else w.laps = signedByte(pool, vs::kPlainLaps);
  w.choice = signedByte(pool, vs::classRules(pool) ? vs::kClassChoice : vs::kPlainChoice);
  w.opponent = vs::classRules(pool) ? signedByte(pool, vs::kClassOpponent) : 0;
  vs::setByte(pool, vs::kStep, kStepRules);
  kit.word(word::kSelV) = 0;
  w.row = 0;
  w.counter = 0;
  vs::setHalf(pool, vs::kPageCounter, 0);
}

// A row's label (font 8) and, on the row the cursor is on, its bar that grows with the page's counter.
void drawRow(MenuKit& kit, vs::Pool& pool, const Words& w, int row, int fade) {
  const int rowY = row * 0x22;
  const int id = row == w.row ? 0xF8 : 0xFB;
  kit.colourSave(kRowSave, row, id);
  kit.colourFade(kRowFade, id, static_cast<int>(127.0f - kit.gauge(kRowGauge, fade, kFadeSteps, 0x7F)));
  const std::uint32_t text = exeText(row == 0 && vs::classRules(pool) ? kit.exeWord(kClassRow) : kit.exeWord(kRowTable + 4 * static_cast<std::uint32_t>(row)));
  kit.text(kRowText, 8, 0x4B, rowY + 0x5F, text, kit.colour(kRowColour, id));
  kit.colourRestore(kRowRestore, row, id);
  if (row != w.row) return;
  const int width = kit.textWidth(kRowWidth, 8, text);
  kit.colourSave(kBarSave, 3, 0xFB);
  kit.colourFade(kBarFade, 0xFB, static_cast<int>(127.0f - kit.gauge(kBarGaugeA, w.counter, kFadeSteps, 0x7F)));
  const int grown = static_cast<int>(kit.gauge(kBarGaugeB, w.counter, kFadeSteps, width / 2));
  kit.spriteWidth(kBarWidth, 0x54, 0x3E, rowY + 0x5D, grown * 2 + 0xE, kit.colour(kBarColourA, 0xFB));
  kit.sprite(kBarSprite, 0x58, grown * 2 + 0x4C, rowY + 0x5D, 0xFFFFFF, 1, kit.colour(kBarColourB, 0xFB));
  kit.colourRestore(kBarRestore, 3, 0xFB);
  kit.sprite(kMarkSprite, 0x5F, 0x28, rowY + 0x60, 0xFFFFFF, 1, kit.colour(kMarkColour, 0xFB));
}

// The values of the first two rows, centred at x = 350 (the laps or the computer cars' choice, and the time of day), and the arrows beside the row the cursor is on.
void drawValues(MenuKit& kit, vs::Pool& pool, const Words& w, int fade) {
  const int rowA = static_cast<int>(kit.exeWord(kRowYs)), rowB = static_cast<int>(kit.exeWord(kRowYs + 4));
  kit.colourSave(kValueSave, 3, 0xFB);
  kit.colourFade(kValueFade, 0xFB, static_cast<int>(127.0f - kit.gauge(kValueGauge, fade, kFadeSteps, 0x7F)));
  int arrowReach;
  std::uint32_t first;
  if (vs::classRules(pool)) {
    first = u1b::bufferText(kit.context().frame, kFormatText, {u1b::FormatArg::text(exeText(kit.exeWord(kStandardTable + 4 * static_cast<std::uint32_t>(w.opponent))))});
    arrowReach = w.row != 0 ? 0 : 0x5A;
  } else {
    first = u1b::bufferText(kit.context().frame, kFormatNumber, {u1b::FormatArg::number(w.laps)});
    arrowReach = w.row != 0 ? 0 : 0x1E;
  }
  int width = kit.textWidth(kValueAWidth, 8, first);
  kit.text(kValueAText, 8, 0x15E - width / 2, rowA, first, kit.colour(kValueAColour, 0xFB));
  const std::uint32_t second = u1b::bufferText(kit.context().frame, kFormatText, {u1b::FormatArg::text(exeText(kit.exeWord(kChoiceTexts + 4 * static_cast<std::uint32_t>(w.choice))))});
  width = kit.textWidth(kValueBWidth, 8, second);
  kit.text(kValueBText, 8, 0x15E - width / 2, rowB, second, kit.colour(kValueBColour, 0xFB));
  if (w.row == 1) arrowReach = 0x32;
  kit.colourRestore(kValueRestore, 3, 0xFB);
  if (arrowReach != 0) vs::arrowPair(kit, pool, 0x15E - arrowReach, arrowReach + 0x15E, (w.row == 0 ? rowA : rowB) + 9, kArrows);
}

}  // namespace

// 0x2B2E30: the third page, the laps (or the computer cars) and the time of day (`0x1E4982A`: 0 set-up, 1 the rows, 3 on to the players' pages, 4 back to the course page).
MenuResult stepVsState03(MenuKit& kit, std::size_t row) {
  (void)row;
  vs::Pool& pool = vs::poolOf(kit.state());
  Words w = wordsOf(pool);
  MenuResult result;
  ++w.counter;
  const std::uint8_t step = vs::byteAt(pool, vs::kStep);
  if (step == kStepRules) {
    runRows(kit, pool, w);
  } else if (step == kStepNext || step == kStepBack) {
    vs::setByte(pool, vs::kNextState, step == kStepNext ? kNextPlayers : kPrevCourse);
    result.code = vs::kNext;
    return result;
  } else if (step == kStepStart) {
    setUp(kit, pool, w);
  }
  const int course = signedByte(pool, vs::classRules(pool) ? vs::kClassCourse : vs::kPlainCourse);
  vs::slotPanel(kit, pool, kCourseNames + static_cast<std::uint32_t>(course % 7) * kCourseNameBytes, 0xF8, kSubText, 0xFB);
  if (halfOf(pool, vs::kPageCounter) < kListStart) {
    vs::setByte(pool, vs::kStripSet, 0);
    vs::setByte(pool, vs::kBackdrop, vs::kBackdropRules);
  } else {
    const int fade = halfOf(pool, vs::kPageCounter) - kListStart;
    for (int i = 0; i < kRows; ++i) drawRow(kit, pool, w, i, fade);
    drawValues(kit, pool, w, fade);
  }
  vs::setHalf(pool, vs::kPageCounter, static_cast<std::uint16_t>(std::min(halfOf(pool, vs::kPageCounter) + 1, kCounterMax)));
  return result;
}

}  // namespace kamata::ui::menu
