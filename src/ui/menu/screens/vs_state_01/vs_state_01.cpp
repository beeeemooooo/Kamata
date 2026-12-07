#include "ui/menu/screens/vs_state_01/vs_state_01.h"

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/prelude.h"
#include "ui/menu/kit/ext/vs_names.h"
#include "ui/menu/kit/ext/vs_panel.h"
#include "ui/menu/screens/vs_entry/vs_pool.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu {

namespace vs = kit::ext::vs;

namespace {

// ---- The sites (the trace's `ra`, probe p5: VS01's ticks) ------------------------------------------------------------------------------------------------------------------------------------------------------------
// 0x2B18C8, the rule list.
constexpr Site kListNav = 0x2B1998, kListConfirm = 0x2B1A18, kListCancel = 0x2B1A44;
constexpr Site kChoiceSave = 0x2B1AE4, kChoiceGauge = 0x2B1AF8, kChoiceFade = 0x2B1B18, kChoiceLetters = 0x2B1B30, kChoiceRestore = 0x2B1B3C;
constexpr vs::ArrowSites kListArrows{0x2B1B58, 0x2B1B70, 0x2B1B84, 0x2B1B9C};
// 0x2B1DA8, the page's rules.
constexpr Site kBarGauge = 0x2B1F4C, kBarColourA = 0x2B1F6C, kBarColourB = 0x2B1F78, kBarLine = 0x2B1F9C;
constexpr Site kSideColourA = 0x2B1FBC, kSideColourB = 0x2B1FC8, kSideLine = 0x2B1FEC, kSideColourC = 0x2B1FFC, kSideColourD = 0x2B200C, kSideLineB = 0x2B2030;

// ---- The game's numbers ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kTitleText = 0x3346A0, kSubText = 0x3346A8, kChoiceTable = 0x3142C0, kChoiceScale = 0x333A2C;   // the executable's strings, the three choices' table and the letters' scale
constexpr std::uint32_t kLines[4] = {0x8A, 0x90, 0xF1, 0xF7};   // the four verticals' x
constexpr int kChoices = 3, kFadeSteps = 0x12, kCounterMax = 0x48, kChoiceCounterMax = 0x24;
constexpr std::uint32_t kStepWait = 1, kStepChoose = 2;   // (step 0 is the set-up: the branch that is neither)
constexpr std::uint32_t kPreludeInfo = 2, kLeaveState = 0xD;   // the prelude word the page switches to; the state VS13 (to the main menu)

std::int32_t signedWord(std::uint32_t v) { return static_cast<std::int32_t>(v); }
int halfOf(const vs::Pool& pool, std::uint32_t address) { return vs::signedHalfAt(pool, address); }

// The pad's part of `0x2B18C8`: the list's navigation (the cursor and its arrow), the confirm and the cancel. 1 chosen (`0x1E49840` is the choice), -1 cancelled, 0 still asking.
int askRule(MenuKit& kit, vs::Pool& pool, std::uint32_t& cursor, int count) {
  kit.word(word::kSelH) = 1;
  if (kit.listNav(kListNav, count, 1, 0, 0)) {
    vs::setByte(pool, vs::kBackdrop, vs::kBackdropRules);
    if (kit.word(word::kSelH) == 0) {
      vs::lightArrow(pool, true);
      cursor = static_cast<std::uint32_t>(signedWord(cursor) - 1);
      vs::setHalf(pool, vs::kPageCounter2, 0);
      if (signedWord(cursor) < 0) cursor = static_cast<std::uint32_t>(count - 1);
    } else if (kit.word(word::kSelH) == 2) {
      vs::lightArrow(pool, false);
      cursor = static_cast<std::uint32_t>(signedWord(cursor) + 1);
      vs::setHalf(pool, vs::kPageCounter2, 0);
      if (count <= signedWord(cursor)) cursor = 0;
    }
  }
  if (kit.listConfirm(kListConfirm, 0) != 0) {
    vs::setByte(pool, vs::kBackdrop, vs::kBackdropRules);
    vs::setWord(pool, vs::kAnswer, cursor);
    return 1;
  }
  if (kit.listCancel(kListCancel, 0) != 0) {
    vs::setByte(pool, vs::kBackdrop, vs::kBackdropRules);
    return -1;
  }
  return 0;
}

// The chosen text in 3D letters, centred on the pose (340, 211) and faded in once the choice's counter has gone past the fade.
void drawChosenText(MenuKit& kit, vs::Pool& pool, std::uint32_t table, std::uint32_t cursor) {
  const std::uint32_t text = kit.exeWord(table + 4 * cursor);
  kit.colourSave(kChoiceSave, 0, 0xF3);
  const float level = kit.gauge(kChoiceGauge, halfOf(pool, vs::kPageCounter2) - kFadeSteps, kFadeSteps, 0x7F);
  kit.colourFade(kChoiceFade, 0xF3, static_cast<int>(127.0f - level));
  letters3d(kit, kChoiceLetters, exeText(text), 0xB300, 340.0f, 211.0f, kit.exeReal(kChoiceScale), true);
  kit.colourRestore(kChoiceRestore, 0, 0xF3);
}

// 0x2B18C8(table, count, first): the choice among the table's texts (the list's two words, gp - 0x5FF0 and gp - 0x5FEC: 0 not asking yet, 1 asking; the cursor). 1 chosen, -1 cancelled, 0 still asking.
int chooseRule(MenuKit& kit, vs::Pool& pool, std::uint32_t table, int count, std::int32_t first) {
  std::uint32_t& asking = vs::frameWord(pool, vs::frame_word::kListStep);
  std::uint32_t& cursor = vs::frameWord(pool, vs::frame_word::kListCursor);
  if (halfOf(pool, vs::kPageCounter2) > kFadeSteps) {
    vs::setByte(pool, vs::kStripSet, 1);
    vs::setByte(pool, vs::kBackdrop, static_cast<std::uint8_t>(vs::kBackdropListFirst + cursor));   // the table {2, 3, 4} by the cursor
  }
  if (asking == 0) {
    vs::setByte(pool, vs::kBackdrop, vs::kBackdropRules);
    vs::setByte(pool, vs::kStripSet, 0);
    asking = 1;
    cursor = static_cast<std::uint32_t>(first);
  }
  if (asking == 1) {
    const int answer = askRule(kit, pool, cursor, count);
    if (answer != 0) {
      asking = 0;
      return answer;
    }
  }
  if (halfOf(pool, vs::kPageCounter2) > kFadeSteps) drawChosenText(kit, pool, table, cursor);
  vs::arrowPair(kit, pool, 0x23, 0x25D, 0xC1, kListArrows);
  vs::setHalf(pool, vs::kPageCounter2, static_cast<std::uint16_t>(halfOf(pool, vs::kPageCounter2) + 1));
  if (halfOf(pool, vs::kPageCounter2) > kChoiceCounterMax) vs::setHalf(pool, vs::kPageCounter2, kCounterMax);
  return 0;
}

// The frame of the page (`0x2B1DA8`, the part after the choice): the title strip and, once the slide has gone past 0x12, the four verticals and the two ladders beside them.
void drawFrame(MenuKit& kit, vs::Pool& pool) {
  vs::slotPanel(kit, pool, kTitleText, 0xF8, kSubText, 0xFB);
  const int slide = halfOf(pool, vs::kPageCounter);
  if (slide > kFadeSteps) {
    const int length = static_cast<int>(kit.gauge(kBarGauge, slide - 0x24, kFadeSteps, 0x280));
    for (const std::uint32_t x : kLines) {
      const std::uint32_t a = kit.colour(kBarColourA, 0xF5);
      const std::uint32_t b = kit.colour(kBarColourB, 0xF5);
      gradientLine(kit, kBarLine, 0, static_cast<int>(x), length, static_cast<int>(x), a, b, 0xFFFFFF);
    }
    for (int k = 1; k < 7; ++k) {
      for (const std::uint32_t base : {kLines[0], kLines[2]}) {
        const bool first = base == kLines[0];
        const std::uint32_t a = kit.colour(first ? kSideColourA : kSideColourC, 0xF5);
        const std::uint32_t b = kit.colour(first ? kSideColourB : kSideColourD, 0xF6);
        const int y = static_cast<int>(base) + k;
        gradientLine(kit, first ? kSideLine : kSideLineB, 0, y, length, y, a, b, 0xFFFFFF);
      }
    }
  }
  vs::setHalf(pool, vs::kPageCounter, static_cast<std::uint16_t>(halfOf(pool, vs::kPageCounter) + 1));
  if (halfOf(pool, vs::kPageCounter) > kCounterMax) vs::setHalf(pool, vs::kPageCounter, kCounterMax);
}

}  // namespace

// 0x2B1DA8: the first page, the choice of the rules (the machine's 0x1E4982A: 0 set-up, 1 the slide in, 2 the choice).
MenuResult stepVsState01(MenuKit& kit, std::size_t row) {
  (void)row;
  vs::Pool& pool = vs::poolOf(kit.state());
  MenuResult result;
  const std::uint8_t step = vs::byteAt(pool, vs::kStep);
  if (step == kStepWait) {
    if (halfOf(pool, vs::kStripCounter) > 0x23) {
      vs::setByte(pool, vs::kStep, kStepChoose);
      kit.word(word::kPrelude) = kPreludeInfo;
    }
    vs::setHalf(pool, vs::kCountersFirst, 0);
  } else if (step > kStepWait) {
    if (step == kStepChoose) {
      const int chosen = chooseRule(kit, pool, kChoiceTable, kChoices, signedWord(vs::wordAt(pool, vs::kRuleListLast)));
      if (chosen == -1) {
        vs::setByte(pool, vs::kNextState, kLeaveState);
        result.code = vs::kNext;
        return result;
      }
      if (chosen == 1) {
        // The answer: 0 the plain rules and 1 the class rules both go to the next rule page (the machine's byte 0x1E4983C says which), 2 leaves; the game's other answers change nothing but the last one kept.
        const std::int32_t pick = signedWord(vs::wordAt(pool, vs::kAnswer));
        if (pick == 0 || pick == 1) {
          vs::setByte(pool, vs::kRules, static_cast<std::uint8_t>(pick));
          vs::setByte(pool, vs::kNextState, step);
        } else if (pick == 2) {
          vs::setByte(pool, vs::kNextState, kLeaveState);
        }
        vs::setWord(pool, vs::kRuleListLast, static_cast<std::uint32_t>(pick));
        result.code = vs::kNext;
        return result;
      }
    }
  } else {
    vs::setByte(pool, vs::kStep, kStepWait);
    vs::setHalf(pool, vs::kStripCounter, 0);
    vs::setHalf(pool, vs::kPageCounter, 0);
    vs::setHalf(pool, vs::kPageCounter2, 0);
    vs::setWord(pool, vs::kRuleListLast, 0);
    vs::setHalf(pool, vs::kCountersFirst, 0);
  }
  drawFrame(kit, pool);
  return result;
}

}  // namespace kamata::ui::menu
