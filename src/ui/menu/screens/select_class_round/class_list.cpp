#include "ui/menu/screens/select_class_round/select_class_round_parts.h"

#include <cstring>

namespace kamata::ui::menu::class_round {

// ---- 0x262558, cases 0 and 1: the class list -------------------------------------------------------------------------------------------------------------------------------------------------------------------
// A career that has beaten a class (`gp_milestones` of 1 or more) is asked which class to race: STANDARD, then EXTRA once a class is beaten, MAXIMUM after two. The list fades in (counter 0 to 0x50, the title lines
// from counter 100), a decision on a row takes the screen on (flag 1, counter 100: the title fades out) to the round list (flag 2, counter 0xA0), the cancel goes back to the mode list.
// Sites: the `jal` address plus 8 (disassembly of 0x262558; this branch is walked by W33).

namespace {

// The class list's hint, the cancel, and the decision that takes the screen on (the title fading out) to the round list.
void classListInput(MenuKit& kit, ClassRound& s) {
  std::uint32_t& flag = kit.word(word::kFlag);
  std::uint32_t& counter = kit.word(word::kCounter);
  std::uint32_t& selV = kit.word(word::kSelV);
  std::uint32_t& timer24 = kit.word(word::kTimer24);
  const std::uint32_t sub = kit.word(word::kSubMode);
  hintSet(kit, kHintClassList, 2);
  if (sub == 1 && kit.listCancel(kClassCancel, 0) != 0) {
    if (flag != 1) {
      kit.layoutBlock(kClassLayout, kit.state().outside[outside_word::kLayoutPage]);   // the argument is `*0x1E306E8`, the loader's pointer: not in any trace block
      kit.enterScreen(kClassEnterModeList, 0x1A, 4, 1);
    }
    flag = 0;
    counter = 0;
  }
  kit.word(word::kTextId) = 1;
  if (counter > 0x3B) kit.word(word::kTextId) = selV + 2;
  if (flag == 1 || (counter > 0x13 && sub == 1 && kit.listConfirm(kClassConfirm, 0) != 0)) {
    if (flag == 0) {
      flag = 1;
      counter = 100;
    }
    if (counter == 0xA0 || (counter != 100 && sub == 1 && kit.pads().pad[0].decision != 0)) {
      timer24 = 0x12;
      flag = 2;
      counter = 0xA0;
      kit.word(word::kTimer18) = 0;
      s.pending = 0;
    }
    const std::uint32_t titleRef = exeText(kFmtTitle);   // (the game copies the title's format into the shared buffer first: no logged call)
    const int titleWidth = kit.textWidth(kClassTitleWidth, 0, titleRef);
    runner::textFaded(kit, kClassTitleLeft, 0, 0x140 - titleWidth / 2, 0x6A, 0xFB, toInt(127.0f - kit.gauge(kClassTitleGauge, asInt(counter) - 100, 0x3C, 0x7F)), titleRef);
    runner::textFaded(kit, kClassTitleRight, 0, 0x142 - titleWidth / 2, 0x6C, 0xF6, toInt(127.0f - kit.gauge(kClassTitleGaugeB, asInt(counter) - 100, 0x3C, 0x7F)), titleRef);
    kit.colourSave(kClassSaveA, 0, 0xFB);
    kit.colourSave(kClassSaveB, 1, 0xF6);
    kit.colourFade(kClassFadeA, 0xFB, toInt(127.0f - kit.gauge(kClassGaugeA, asInt(counter) - 100, 0x3C, 0x7F)));
    kit.colourFade(kClassFadeB, 0xF6, toInt(127.0f - kit.gauge(kClassGaugeB, asInt(counter) - 100, 0x3C, 0x7F)));
    classPlate(kit, kClassPlateColourA, 0xFB, 0x7A, 0x91, selV);
    classPlate(kit, kClassPlateColourB, 0xF6, 0x7C, 0x93, selV);
    kit.colourRestore(kClassRestoreA, 0, 0xFB);
    kit.colourRestore(kClassRestoreB, 1, 0xF6);
  }
}

}  // namespace

MenuResult classList(MenuKit& kit, ClassRound& s) {
  classListInput(kit, s);
  std::uint32_t& flag = kit.word(word::kFlag);
  std::uint32_t& counter = kit.word(word::kCounter);
  std::uint32_t& selV = kit.word(word::kSelV);
  std::uint32_t& timer24 = kit.word(word::kTimer24);
  const career::Record& record = kit.record();
  const int rows = record.gp_milestones + 1;
  if (flag == 0 && kit.listNav(kClassNav, rows, 0, 0, 0)) timer24 = 0;
  ++timer24;
  if (counter != 0x50) ++counter;
  const int c = asInt(counter);
  runner::textFaded(kit, kClassHeadText, 0, 0x10, 0x43, 0xFB, toInt(127.0f - kit.gauge(kClassHeadGauge, c, 0x3C, 0x7F)), exeText(kFmtHeader));
  const std::uint32_t lineRefs[3] = {exeText(0x32C1D0), exeText(0x32C1E0), exeText(0x32C220)};
  const int lineFont[3] = {0, 5, 5};
  const int lineY[3] = {0x62, 0x7A, 0x84};
  for (int i = 0; i < 3; ++i) {
    const int width = kit.textWidth(kClassLineWidth[i], lineFont[i], lineRefs[i]);
    runner::textFaded(kit, kClassLineTextA[i], lineFont[i], 0x140 - width / 2, lineY[i], 0xFB, toInt(127.0f - kit.gaugeEased(kClassLineEaseA[i], c, 0x3C, 100, 0xA0, 0x7F)), lineRefs[i]);
    runner::textFaded(kit, kClassLineTextB[i], lineFont[i], 0x142 - width / 2, lineY[i] + 2, 0xF6, toInt(127.0f - kit.gaugeEased(kClassLineEaseB[i], c, 0x3C, 100, 0xA0, 0x7F)), lineRefs[i]);
  }
  const int top = record.gp_milestones == 1 ? 0x10 : 0;
  kit.colourSave(kClassSave2A, 0, 0xFB);
  kit.colourSave(kClassSave2B, 1, 0xF6);
  kit.colourFade(kClassFade2A, 0xFB, toInt(127.0f - kit.gauge(kClassGauge2A, asInt(timer24), 0x12, 0x7F)));
  kit.colourFade(kClassFade2B, 0xFB, toInt(127.0f - kit.gaugeEased(kClassEase2A, c, 0x3C, 100, 0xA0, 0x7F)));
  kit.colourFade(kClassFade2C, 0xF6, toInt(127.0f - kit.gauge(kClassGauge2C, asInt(timer24), 0x12, 0x7F)));
  kit.colourFade(kClassFade2D, 0xF6, toInt(127.0f - kit.gaugeEased(kClassEase2C, c, 0x3C, 100, 0xA0, 0x7F)));
  const std::uint32_t nameRef = inlineLabel(kClassFunction, selV + 1);
  const int nameWidth = kit.textWidth(kClassNameWidth, 0, nameRef);
  const int half = toInt(kit.gauge(kClassCursorGauge, asInt(timer24), 0x12, nameWidth / 2));
  const int cursorWidth = half * 2 + 0xE;
  const int cursorY = top + asInt(selV) * 0x20 + 0x9C;
  kit.spriteWidth(kClassCursorBar[0], 0x54, 0x134 - half, cursorY, cursorWidth, kit.colour(kClassCursorColour[0], 0xFB));
  kit.spriteWidth(kClassCursorBar[1], 0x54, 0x136 - half, cursorY + 2, cursorWidth, kit.colour(kClassCursorColour[1], 0xF6));
  kit.sprite(kClassCursorSide[0], 0x58, half + 0x142, cursorY, 0xFFFFFF, 1, kit.colour(kClassCursorSideColour[0], 0xFB));
  kit.sprite(kClassCursorSide[1], 0x58, half + 0x144, cursorY + 2, 0xFFFFFF, 1, kit.colour(kClassCursorSideColour[1], 0xF6));
  kit.colourRestore(kClassRestore2A, 0, 0xFB);
  kit.colourRestore(kClassRestore2B, 1, 0xF6);
  kit.colourSave(kClassSave3A, 0, 0xFB);
  kit.colourSave(kClassSave3B, 1, 0xF8);
  kit.colourSave(kClassSave3C, 2, 0xF6);
  const int ids[3] = {0xFB, 0xF8, 0xF6};
  for (int i = 0; i < 3; ++i) kit.colourFade(kClassFade3[i], ids[i], toInt(127.0f - kit.gaugeEased(kClassEase3[i], c, 0x3C, 100, 0xA0, 0x7F)));
  int y = top + 0xA0;
  for (int i = 0; i < rows; ++i) {
    // The three names the function builds on its stack, nine bytes apart; a row past them (a card with more milestones than the list has names) reads the zeroed stack: the empty text.
    const std::uint32_t label = i < 3 ? inlineLabel(kClassFunction, asWord(i) + 1) : stackSlotText(kExeTextEmpty, asWord(i) * 9);
    const bool chosen = asInt(selV) == i;
    const int width = kit.textWidth(chosen ? kClassRowWidthOn : kClassRowWidthOff, 0, label);
    const int x = 0x140 - width / 2;
    kit.text(chosen ? kClassRowTextOn : kClassRowTextOff, 0, x, y, label, kit.colour(chosen ? kClassRowColourOn : kClassRowColourOff, chosen ? 0xF8 : 0xFB));
    kit.text(kClassRowShadowText, 0, x + 2, y + 2, label, kit.colour(kClassRowShadowColour, 0xF6));
    y += 0x20;
  }
  kit.colourRestore(kClassRestore3A, 0, 0xFB);
  kit.colourRestore(kClassRestore3B, 1, 0xF8);
  kit.colourRestore(kClassRestore3C, 2, 0xF6);
  kit.colourSave(kClassSave4, 0, 0xF3);
  kit.colourFade(kClassFade4, 0xF3, toInt(127.0f - kit.gaugeEased(kClassEase4, c, 0x3C, 100, 0xA0, 0x7F)));
  const int rule = toInt(kit.gauge(kClassRuleGauge, c, 0x1E, 0x82));
  const std::uint32_t ruleA = kit.colour(kClassRuleColourA, 0xF3);
  const std::uint32_t ruleB = kit.colour(kClassRuleColourB, 0xF3);
  gradientLine(kit, kClassRule, 0x140 - rule, 0x72, rule + 0x140, 0x72, ruleA, ruleB, 0xFFFFFF);
  kit.colourRestore(kClassRestore4, 0, 0xF3);
  runner::classBackdrop(kit, 0, 0);
  return MenuResult{};
}

}  // namespace kamata::ui::menu::class_round
