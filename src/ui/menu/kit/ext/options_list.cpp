#include "ui/menu/kit/ext/options_list.h"

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::options {

namespace {

// The calls of `0x290B98`, by their return addresses.
constexpr Site kSlideGauge = 0x290C74, kHeaderColour = 0x290CB0, kHeaderDraw = 0x290CC8;
constexpr Site kItemSelected = 0x290D38, kItemGauge = 0x290D60, kItemFaded = 0x290D84;
constexpr Site kLineSave = 0x290DA4, kLineFadeGauge = 0x290DC4, kLineFade = 0x290DDC, kLineWidthGauge = 0x290DEC;
constexpr Site kLineAColour0 = 0x290E10, kLineAColour1 = 0x290E1C, kLineA = 0x290E40, kLineBColour0 = 0x290E50, kLineBColour1 = 0x290E5C, kLineB = 0x290E80, kLineRestore = 0x290E8C;
constexpr Site kRuleSave = 0x290E98, kRuleFadeGauge = 0x290EAC, kRuleFade = 0x290EC4, kRuleTextWidth = 0x290EDC, kRuleLengthGauge = 0x290EF8;
constexpr Site kRuleColour0 = 0x290F14, kRuleColour1 = 0x290F20, kRule = 0x290F44, kRuleRestore = 0x290F50;
constexpr Site kArrowGauge = 0x290F60, kArrowLeft = 0x290F98, kArrowRight = 0x290FB8;

constexpr std::uint32_t kPacketWriter = 0x258350;   // `0x258350(0x14)`: writes a packet through the unlogged `0x21F980`
constexpr int kColourLine = 0xF3, kColourBright = 0xFB, kColourDim = 0xF7;
constexpr int kSlideStart = 100, kSlideIn = 0x3C, kSlideOut = 0x82;
constexpr std::uint32_t kOptionsScreen = 5;
constexpr std::uint32_t kArrowTint = 0x808080;

std::uint32_t asWord(int value) { return static_cast<std::uint32_t>(value); }
int asInt(std::uint32_t value) { return static_cast<std::int32_t>(value); }
int toInt(float value) { return static_cast<int>(value); }   // `0x2D2C40`: the float's integer part

std::uint32_t labelText(int item) { return exeText(kLabelTable + static_cast<std::uint32_t>(item) * kLabelStride); }

}  // namespace

int labelColour(const MenuPads& pads, int item) {
  if (static_cast<std::int32_t>(pads.pad[0].mode) < 1 && item == 0) return kColourDim;
  if (static_cast<std::int32_t>(pads.pad[1].mode) < 1 && item == 1) return kColourDim;
  return kColourBright;
}

void slidingList(MenuKit& kit, int item, Site callSite) {
  std::uint32_t& counterWord = kit.word(word::kCounter);
  const std::uint32_t subMode = kit.word(word::kSubMode);
  // The slide: on the way out (the leaving fades, sub-modes 2 and 3, and the options menu's own entry) the counter runs down from 100 (100 itself jumps to 0x3C), else up to 0x3C or 0x82 and stops there.
  if (subMode - 2u < 2u || (kit.word(word::kScreen) == kOptionsScreen && subMode == 0)) {
    const bool wasStart = asInt(counterWord) == kSlideStart;
    counterWord -= 1;
    if (wasStart) counterWord = kSlideIn;
  } else {
    std::uint32_t step = 0;
    if (asInt(counterWord) != kSlideIn) step = asInt(counterWord) != kSlideOut ? 1u : 0u;
    counterWord += step;
  }
  const int counter = asInt(counterWord);
  view::MenuCallFrame& frame = kit.context().frame;

  const int slide = toInt(kit.gauge(kSlideGauge, counter - kSlideStart, 0x1E, item * -kRowStep));
  kit.text(kHeaderDraw, 0, 0xE, 0xF, kit::ext::u1b::bufferText(frame, options::kHeaderText), kit.colour(kHeaderColour, kColourLine));
  int y = kFirstRowY;
  for (int i = 0; i < kItemCount; ++i) {
    const std::uint32_t label = kit::ext::u1b::bufferText(frame, kLabelTable + static_cast<std::uint32_t>(i) * kLabelStride);
    const int colourId = labelColour(kit.pads(), i);
    if (item == i) {
      kit.textFaded(kItemSelected, 2, 0x30, item * kRowStep + slide + kFirstRowY, label, colourId, 0);
    } else if (counter != kSlideOut) {
      const int alpha = toInt(kit.gauge(kItemGauge, counter - kSlideStart, 0x1E, 0x7F));
      kit.textFaded(kItemFaded, 2, 0x30, y, label, colourId, alpha);
    }
    y += kRowStep;
  }

  // The two header lines of the item's row, which grow with the slide.
  kit.colourSave(kLineSave, 0, kColourLine);
  kit.colourFade(kLineFade, kColourLine, toInt(127.0f - kit.gauge(kLineFadeGauge, counter, 0x1E, 0x7F)));
  const int lineEnd = toInt(kit.gauge(kLineWidthGauge, counter, 0x1E, 0x280));
  const int rowTop = item * kRowStep + slide;
  const int yA = rowTop + 0x20;
  {
    const std::uint32_t c0 = kit.colour(kLineAColour0, kColourLine);
    const std::uint32_t c1 = kit.colour(kLineAColour1, kColourLine);
    gradientLine(kit, kLineA, 0, yA, lineEnd, yA, c0, c1, 0xFFFFFF);
  }
  const int yB = rowTop + 0x39;
  {
    const std::uint32_t c0 = kit.colour(kLineBColour0, kColourLine);
    const std::uint32_t c1 = kit.colour(kLineBColour1, kColourLine);
    gradientLine(kit, kLineB, 0, yB, lineEnd, yB, c0, c1, 0xFFFFFF);
  }
  kit.colourRestore(kLineRestore, 0, kColourLine);

  // The rule after the item's label, and its two arrows.
  kit.colourSave(kRuleSave, 0, kColourLine);
  kit.colourFade(kRuleFade, kColourLine, toInt(127.0f - kit.gauge(kRuleFadeGauge, counter - kSlideStart, 0x1E, 0x7F)));
  const int ruleStart = kit.textWidth(kRuleTextWidth, 2, labelText(item)) + 0x3C;
  const int ruleLength = toInt(kit.gauge(kRuleLengthGauge, counter - kSlideStart, 0x1E, 0x264 - ruleStart));
  const int yC = rowTop + 0x2C;
  {
    const std::uint32_t c0 = kit.colour(kRuleColour0, kColourLine);
    const std::uint32_t c1 = kit.colour(kRuleColour1, kColourLine);
    gradientLine(kit, kRule, ruleStart, yC, ruleStart + ruleLength, yC, c0, c1, 0xFFFFFF);
  }
  kit.colourRestore(kRuleRestore, 0, kColourLine);
  const int arrowAlpha = toInt(kit.gauge(kArrowGauge, counter, 0x1E, 0x7F));
  const std::uint32_t arrowColour = kArrowTint + asWord(arrowAlpha) * 0x1000000u;
  kit.sprite(kArrowLeft, 0x34, 0, yA, 0xFFFFFF, 1, arrowColour);
  kit.sprite(kArrowRight, 0x35, ruleStart + ruleLength - 1, yA, 0xFFFFFF, 1, arrowColour);
  kit.directPacket(callSite, kPacketWriter, {0x14, 0, 0, 0});
}

}  // namespace kamata::ui::menu::options
