#include "ui/menu/screens/new_entry_difficulty/new_entry_difficulty.h"

#include "career/new_record.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/entry_backdrop.h"
#include "ui/menu/kit/ext/exe_tables.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/kit/ext/prelude.h"

namespace kamata::ui::menu {

namespace {

// ---- Sites (the jal's address plus 8; every one is read from the disassembly and all but the Back and cancel calls are proved by the walk) -----------------------------------------------------------------------------
// 0x283C80, the title (called from the dispatcher at 0x24F80C; its last call is a tail call, so it keeps that return address).
constexpr Site kTitleLetters = 0x283CF4, kTitleColourA = 0x283CFC, kTitleColourB = 0x283D08, kTitleLine = 0x283D2C, kTitleWidth = 0x283D48, kTitleTextColour = 0x283D64, kTitleText = 0x24F814;
// 0x285958, the logic.
constexpr Site kListNav = 0x2859C4, kHintSet = 0x2859F4, kFadeIn = 0x285A08, kListConfirm = 0x285A3C, kFadeOutPlay = 0x285A4C, kEnterNames = 0x285A8C, kListCancel = 0x285AC0, kFadeOutBack = 0x285AD0, kEnterMain = 0x285AE4;
// 0x283D90, the list.
constexpr Site kHeadWidth = 0x283E38, kHeadColour = 0x283E54, kHeadText = 0x283E6C, kArrowColourA = 0x283E74, kArrowA = 0x283E8C, kArrowColourB = 0x283E94, kArrowB = 0x283EAC;
constexpr Site kItemSave = 0x283EC0, kSelGauge = 0x283EDC, kSelFade = 0x283EFC, kSelOffsetA = 0x283F2C, kSelOffsetB = 0x283F48, kPrevGauge = 0x283F70, kPrevFade = 0x283F88, kPrevOffsetA = 0x283FB8, kPrevOffsetB = 0x283FCC;
constexpr Site kIdleFade = 0x283FDC, kItemLetters = 0x284048, kItemRestore = 0x284054;

// ---- The game's numbers ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kTitleText1 = 0x32E580, kWelcomeText = 0x32E590, kHeadingText = 0x32E5D0;   // strings in the executable
constexpr std::uint32_t kLabelFunction = 0x283D90;   // the three level names are built from immediates in this function's code (slots 1 to 3, in the order of the list)
constexpr int kItems = 3, kFadeSteps = 0x12, kFirstActiveCounter = 0x3D, kCounterEnd = 0x78;
constexpr std::uint32_t kSubFadeIn = 0, kSubWait = 1, kSubPlay = 2, kSubBack = 3;
constexpr std::uint32_t kTitleScale = 0x333804, kItemScale = 0x333808;   // the letters' scale words (gp - 0x6E6C, gp - 0x6E68), the executable's floats

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }

}  // namespace

// 0x283C80. The last call is a tail call, so its site is the caller's: 0x24F814 from the dispatcher (this screen), 0x285B4C from the name entry (screen 0x13, which shares the title).
void drawNewEntryTitle(MenuKit& kit, Site textSite) {
  letters3d(kit, kTitleLetters, exeText(kTitleText1), 0xB000, 320.0f, 29.0f, kit.exeReal(kTitleScale), true);
  const std::uint32_t a = kit.colour(kTitleColourA, 0xF3);
  const std::uint32_t b = kit.colour(kTitleColourB, 0xF3);
  gradientLine(kit, kTitleLine, 100, 0x21, 0x21C, 0x21, a, b, 0xFFFFFF);
  const int width = kit.textWidth(kTitleWidth, 6, exeText(kWelcomeText));
  const std::uint32_t colour = kit.colour(kTitleTextColour, 0xFB);
  kit.text(textSite, 6, 0x140 - width / 2, 0x24, exeText(kWelcomeText), colour);
}

namespace {

// 0x283D90
void drawList(MenuKit& kit) {
  std::uint32_t& timer = kit.word(word::kTimer20);
  ++timer;
  const int step = asInt(timer);
  const int selected = asInt(kit.word(word::kSelV));
  const int previous = asInt(kit.word(word::kSelVPrev));

  const int width = kit.textWidth(kHeadWidth, 2, exeText(kHeadingText));
  std::uint32_t colour = kit.colour(kHeadColour, 0xFB);
  kit.text(kHeadText, 2, 0x140 - width / 2, 0x44, exeText(kHeadingText), colour);
  colour = kit.colour(kArrowColourA, 0xF3);
  arrow(kit, kArrowA, 0x140, 0x96, 0x16, 0, colour);
  colour = kit.colour(kArrowColourB, 0xF3);
  arrow(kit, kArrowB, 0x140, 0x10A, 0x16, 1, colour);

  for (int item = 0; item < kItems; ++item) {
    kit.colourSave(kItemSave, 0, 0xF3);
    const bool movedDown = selected - 1 == previous || (selected == 0 && previous == 2);
    float offset;
    if (selected == item) {
      const float level = kit.gauge(kSelGauge, step, kFadeSteps, 0x7F);
      kit.colourFade(kSelFade, 0xF3, static_cast<int>(127.0f - level));
      if (movedDown) offset = 80.0f - kit.gauge(kSelOffsetA, step, kFadeSteps, 0x50);
      else offset = kit.gauge(kSelOffsetB, step, kFadeSteps, 0x50) - 80.0f;
    } else if (previous == item) {
      const float level = kit.gauge(kPrevGauge, step, kFadeSteps, 0x7F);
      kit.colourFade(kPrevFade, 0xF3, static_cast<int>(level));
      if (movedDown) offset = -kit.gauge(kPrevOffsetA, step, kFadeSteps, 0x50);
      else offset = kit.gauge(kPrevOffsetB, step, kFadeSteps, 0x50);
    } else {
      kit.colourFade(kIdleFade, 0xF3, 0x7F);
      offset = 0.0f;
    }
    letters3d(kit, kItemLetters, inlineLabel(kLabelFunction, static_cast<std::uint32_t>(item) + 1), 0xB300, 350.0f, offset + 226.0f, kit.exeReal(kItemScale), true);
    kit.colourRestore(kItemRestore, 0, 0xF3);
  }
  kit::ext::entry::backdrop(kit);
}

// 0x285958
void runLogic(MenuKit& kit) {
  std::uint32_t& counter = kit.word(word::kCounter);
  std::uint32_t& subMode = kit.word(word::kSubMode);
  std::uint32_t& selection = kit.word(word::kSelV);
  ++counter;
  bool setTextId = true;
  if (asInt(counter) != kCounterEnd) {
    if (asInt(counter) < kFirstActiveCounter || subMode > 1 || !kit.listNav(kListNav, 3, 0, 0, 0)) setTextId = false;
    else kit.word(word::kTimer20) = 0;
  }
  if (setTextId) kit.word(word::kTextId) = 8 - selection;

  if (subMode == kSubFadeIn) {
    hintSet(kit, kHintSet, 2);
    kit.word(word::kTimer20) = 0x12;
    kit.word(word::kTextId) = 5;
    if (kit.fadeInStep(kFadeIn) == 1) subMode = kSubWait;
  }
  if (subMode == kSubPlay || (subMode == kSubWait && kit.listConfirm(kListConfirm, 0) != 0)) {
    if (!kit.fadeOutStep(kFadeOutPlay)) {
      subMode = kSubPlay;
    } else {
      // The chosen level is the record's difficulty (2 for the top row). The game then builds the new record (`0x27A3E8`, which reads the difficulty back from the record) and clears the award list (`0x251620`): the
      // career layer's `fresh_record` over the defaults read from the executable. Where no reader ran the difficulty alone is written, as before.
      const std::int8_t difficulty = static_cast<std::int8_t>(2 - static_cast<int>(selection & 0xFF));
      const kit::ext::exe::ExeTables* tables = kit.context().tables.exe;
      if (tables && tables->recordDefaults) kit.record() = career::fresh_record(*tables->recordDefaults, kit.record(), difficulty);
      else kit.record().difficulty = difficulty;
      kit.enterScreen(kEnterNames, 0x13, -1, 1);
      kit.word(word::kState) = 0;
      subMode = 0;
    }
  }
  if (subMode == kSubBack || (subMode == kSubWait && kit.listCancel(kListCancel, 0) != 0)) {
    if (!kit.fadeOutStep(kFadeOutBack)) {
      subMode = kSubBack;
    } else {
      kit.enterScreen(kEnterMain, 4, 2, 1);
      kit.word(word::kState) = 0;
      kit.word(word::kPrelude) = kPreludeNone;
      subMode = 0;
    }
  }
}

}  // namespace

MenuResult stepNewEntryDifficulty(MenuKit& kit, std::size_t row) {
  (void)row;   // no private state: the screen's words are the block's
  drawNewEntryTitle(kit, kTitleText);
  runLogic(kit);
  drawList(kit);
  return MenuResult{};
}

}  // namespace kamata::ui::menu
