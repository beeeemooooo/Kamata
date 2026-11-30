#include "ui/menu/kit/ext/time_attack_page.h"

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/runner_draw.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::kit::ext {

namespace {

namespace u1b = kit::ext::u1b;

// 0x280E38 (the jal's address plus 8, from the disassembly: not proved by a walk).
constexpr Site kHeadGauge = 0x280F3C, kHeadText = 0x280F68;
constexpr Site kTitleEase = 0x280FA8, kTitleText = 0x280FD4, kTitleShadowEase = 0x280FEC, kTitleShadowText = 0x281010;
constexpr Site kLineWidth = 0x28102C, kLineEase = 0x281050, kLineText = 0x28107C, kLineShadowEase = 0x281094, kLineShadowText = 0x2810B8;
constexpr Site kNoteWidth = 0x2810D4, kNoteEase = 0x2810F8, kNoteText = 0x281124, kNoteShadowEase = 0x28113C, kNoteShadowText = 0x281160;
constexpr Site kBarSave = 0x28116C, kBarGaugeA = 0x28117C, kBarFadeA = 0x281194, kBarEase = 0x2811AC, kBarFadeB = 0x2811C4, kBarWidth = 0x2811DC, kBarGaugeB = 0x2811F4, kBarColourA = 0x281228;
constexpr Site kBarSpriteWidth = 0x281240, kBarColourB = 0x281254, kBarSpriteEnd = 0x281274, kBarRestore = 0x281280;
constexpr Site kSaveHot = 0x28128C, kSaveLit = 0x281298, kSaveShadow = 0x2812A4, kFadeHotEase = 0x2812BC, kFadeHot = 0x2812D4, kFadeLitEase = 0x2812EC, kFadeLit = 0x281304, kFadeShadowEase = 0x28131C, kFadeShadow = 0x281334;
constexpr Site kItemWidthLit = 0x281370, kItemColourLit = 0x281388, kItemTextLit = 0x2813A0, kItemWidthDim = 0x2813B0, kItemColourDim = 0x2813C8, kItemTextDim = 0x2813E0, kShadowColour = 0x281400, kShadowText = 0x281420;
constexpr Site kRestoreHot = 0x28143C, kRestoreLit = 0x281450, kRestoreShadow = 0x28145C, kRuleSave = 0x281468, kRuleEase = 0x281480, kRuleFade = 0x2814A0, kRuleGauge = 0x2814B0, kRuleColourA = 0x2814CC, kRuleColourB = 0x2814DC;
constexpr Site kRuleLine = 0x281500, kRuleRestore = 0x28150C;

constexpr std::uint32_t kLabelFunction = 0x280E38;   // STANDARD, EXTRA and DUEL are built from immediates on the page's own stack, nine bytes apart (the first walk found the course type page's function, 0x280920, wrong here)
constexpr std::uint32_t kHeadString = 0x32E200, kTitleString = 0x32E210, kLineString = 0x32E220, kNoteString = 0x32E260;
constexpr std::size_t kHotWord = blockIndex(0x1E30824);

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }
int fadeStep(MenuKit& kit, Site ease, int counter) { return static_cast<int>(127.0f - kit.gaugeEased(ease, counter, 0x3C, 100, 0xA0, 0x7F)); }

}  // namespace

void timeAttackClassPage(MenuKit& kit, int count) {
  std::uint32_t& hot = kit.word(kHotWord);
  std::uint32_t& counter = kit.word(word::kCounter);
  ++hot;
  if (counter != 0x50) ++counter;
  const int step = asInt(counter);
  const int selected = asInt(kit.word(word::kSelV));
  const int base = (3 - count) * 0x10;
  const auto text = [&](std::uint32_t format) { return u1b::bufferText(kit.context().frame, format); };

  kit.textFaded(kHeadText, 0, 0x10, 0x43, text(kHeadString), 0xFB, static_cast<int>(127.0f - kit.gauge(kHeadGauge, step, 0x3C, 0x7F)));
  std::uint32_t line = text(kTitleString);
  int width = kit.textWidth(0x280F84, 0, line);
  kit.textFaded(kTitleText, 0, 0x140 - width / 2, 0x62, line, 0xFB, fadeStep(kit, kTitleEase, step));
  kit.textFaded(kTitleShadowText, 0, 0x142 - width / 2, 100, line, 0xF6, fadeStep(kit, kTitleShadowEase, step));
  line = text(kLineString);
  width = kit.textWidth(kLineWidth, 5, line);
  kit.textFaded(kLineText, 5, 0x140 - width / 2, 0x78, line, 0xFB, fadeStep(kit, kLineEase, step));
  kit.textFaded(kLineShadowText, 5, 0x142 - width / 2, 0x7A, line, 0xF6, fadeStep(kit, kLineShadowEase, step));
  line = text(kNoteString);
  width = kit.textWidth(kNoteWidth, 5, line);
  kit.textFaded(kNoteText, 5, 0x140 - width / 2, 0x84, line, 0xFB, fadeStep(kit, kNoteEase, step));
  kit.textFaded(kNoteShadowText, 5, 0x142 - width / 2, 0x86, line, 0xF6, fadeStep(kit, kNoteShadowEase, step));

  // The selection bar under the chosen item.
  kit.colourSave(kBarSave, 0, 0xFB);
  kit.colourFade(kBarFadeA, 0xFB, static_cast<int>(127.0f - kit.gauge(kBarGaugeA, asInt(hot), 0x12, 0x7F)));
  kit.colourFade(kBarFadeB, 0xFB, fadeStep(kit, kBarEase, step));
  const int barWidth = kit.textWidth(kBarWidth, 0, inlineLabel(kLabelFunction, static_cast<std::uint32_t>(selected) + 1));
  const int grow = static_cast<int>(kit.gauge(kBarGaugeB, asInt(hot), 0x12, barWidth / 2));
  const int barY = selected * 0x20 + base + 0xA0;
  std::uint32_t colour = kit.colour(kBarColourA, 0xFB);
  kit.spriteWidth(kBarSpriteWidth, 0x54, 0x134 - grow, barY, grow * 2 + 0xE, colour);
  colour = kit.colour(kBarColourB, 0xFB);
  kit.sprite(kBarSpriteEnd, 0x58, grow + 0x142, barY, 0xFFFFFF, 1, colour);
  kit.colourRestore(kBarRestore, 0, 0xFB);

  // The items, each with a shadow.
  kit.colourSave(kSaveHot, 0, 0xFB);
  kit.colourSave(kSaveLit, 1, 0xF8);
  kit.colourSave(kSaveShadow, 2, 0xF6);
  kit.colourFade(kFadeHot, 0xFB, fadeStep(kit, kFadeHotEase, step));
  kit.colourFade(kFadeLit, 0xF8, fadeStep(kit, kFadeLitEase, step));
  kit.colourFade(kFadeShadow, 0xF6, fadeStep(kit, kFadeShadowEase, step));
  int y = base + 0xA4, shadowY = base + 4 + 0xA2;
  for (int i = 0; i < count; ++i, y += 0x20, shadowY += 0x20) {
    const std::uint32_t label = inlineLabel(kLabelFunction, static_cast<std::uint32_t>(i) + 1);
    int x;
    if (selected == i) {
      x = 0x140 - kit.textWidth(kItemWidthLit, 0, label) / 2;
      colour = kit.colour(kItemColourLit, 0xF8);
      kit.text(kItemTextLit, 0, x, y, label, colour);
    } else {
      x = 0x140 - kit.textWidth(kItemWidthDim, 0, label) / 2;
      colour = kit.colour(kItemColourDim, 0xFB);
      kit.text(kItemTextDim, 0, x, y, label, colour);
    }
    colour = kit.colour(kShadowColour, 0xF6);
    kit.text(kShadowText, 0, x + 2, shadowY, label, colour);
  }
  kit.colourRestore(kRestoreHot, 0, 0xFB);
  kit.colourRestore(kRestoreLit, 1, 0xF8);
  kit.colourRestore(kRestoreShadow, 2, 0xF6);

  // The rule under the title, then the class screen's backdrop (not ported).
  kit.colourSave(kRuleSave, 0, 0xF3);
  kit.colourFade(kRuleFade, 0xF3, fadeStep(kit, kRuleEase, step));
  const int half = static_cast<int>(kit.gauge(kRuleGauge, step, 0x1E, 0x82));
  const std::uint32_t a = kit.colour(kRuleColourA, 0xF3);
  const std::uint32_t b = kit.colour(kRuleColourB, 0xF3);
  gradientLine(kit, kRuleLine, 0x140 - half, 0x72, half + 0x140, 0x72, a, b, 0xFFFFFF);
  kit.colourRestore(kRuleRestore, 0, 0xF3);
  runner::classBackdrop(kit, 1, 0);
}

}  // namespace kamata::ui::menu::kit::ext
