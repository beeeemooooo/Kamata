#include "ui/menu/kit/ext/vs_panel.h"

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/vs_names.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::kit::ext::vs {

namespace {

// ---- 0x2B1368: the sites (the trace's `ra`, probe p5: the rule pages' ticks) ---------------------------------------------------------------------------------------------------------------------------------
constexpr Site kBarGauge = 0x2B13EC, kBarColour = 0x2B140C, kBarLine = 0x2B1430;
constexpr Site kRuleGauge = 0x2B1464, kRuleColourA = 0x2B1478, kRuleColourB = 0x2B1484, kRuleLine = 0x2B14A8;
constexpr Site kTitleSave = 0x2B14C4, kTitleGauge = 0x2B14E0, kTitleFade = 0x2B14F8, kSubSave = 0x2B1504, kSubGauge = 0x2B1518, kSubFade = 0x2B1530;
constexpr Site kTitleColour = 0x2B1538, kTitleText = 0x2B1550, kTitleWidth = 0x2B1564, kSubColour = 0x2B1570, kSubText = 0x2B1588, kSubRestore = 0x2B1594, kTitleRestore = 0x2B15A0;

constexpr int kCounterEnd = 0x36, kRuleStart = 5, kTextStart = 0x24, kSteps = 0x12, kBarEnd = 0x280;

// The three timers' fade: `127 - gauge(...)`, the colour entry's alpha step.
int fadeStep(float gauge) { return static_cast<int>(127.0f - gauge); }

}  // namespace

void slotPanel(MenuKit& kit, Pool& pool, std::uint32_t title, int titleColour, std::uint32_t sub, int subColour) {
  if (signedHalfAt(pool, kStripCounter) < kCounterEnd) setHalf(pool, kStripCounter, static_cast<std::uint16_t>(signedHalfAt(pool, kStripCounter) + 1));
  const int step = signedHalfAt(pool, kStripCounter);
  const int width = static_cast<int>(kit.gauge(kBarGauge, step, kSteps, kBarEnd));
  for (int y = 0x15; y < 0x25; y += 5) {
    const std::uint32_t colour = kit.colour(kBarColour, 0xF3);
    gradientLine(kit, kBarLine, kBarEnd - width, y, kBarEnd, y, 0, colour, 0xFFFFFF);
  }
  if (step > kRuleStart) {
    const int length = static_cast<int>(kit.gauge(kRuleGauge, step - 6, kSteps, kBarEnd));
    const std::uint32_t a = kit.colour(kRuleColourA, 0xF3);
    const std::uint32_t b = kit.colour(kRuleColourB, 0xF3);
    gradientLine(kit, kRuleLine, 0, 0x29, length, 0x29, a, b, 0xFFFFFF);
  }
  if (step <= kTextStart) return;
  kit.colourSave(kTitleSave, 0, titleColour);
  kit.colourFade(kTitleFade, titleColour, fadeStep(kit.gauge(kTitleGauge, step - kTextStart, kSteps, 0x7F)));
  kit.colourSave(kSubSave, 1, subColour);
  kit.colourFade(kSubFade, subColour, fadeStep(kit.gauge(kSubGauge, step - kTextStart, kSteps, 0x7F)));
  kit.text(kTitleText, 1, 0x19, 0x17, exeText(title), kit.colour(kTitleColour, titleColour));
  if (kit.exeByte(sub) != 0) {
    const int at = kit.textWidth(kTitleWidth, 1, exeText(title));
    kit.text(kSubText, 1, at + 0x21, 0x17, exeText(sub), kit.colour(kSubColour, subColour));
  }
  kit.colourRestore(kSubRestore, 1, subColour);
  kit.colourRestore(kTitleRestore, 0, titleColour);
}

void stepArrowTimers(Pool& pool) {
  for (std::uint32_t at = kArrowTimersFirst; at <= kArrowTimersLast; ++at) {
    std::int8_t timer = signedByteAt(pool, at);
    if (timer > 10) timer = 0;
    if (timer != 0) ++timer;
    setByte(pool, at, static_cast<std::uint8_t>(timer));
  }
}

void arrowPair(MenuKit& kit, Pool& pool, int leftX, int rightX, int y, const ArrowSites& sites) {
  constexpr int kArrowSize = 0x14, kLeft = 2, kRight = 3;
  constexpr int kColourRunning = 0xF0, kColourIdle = 0xF5;
  const bool leftRunning = signedByteAt(pool, kArrowTimerLeft) > 0;
  arrow(kit, sites.left, leftX, y, kArrowSize, kLeft, kit.colour(sites.leftColour, leftRunning ? kColourRunning : kColourIdle));
  const bool rightRunning = signedByteAt(pool, kArrowTimerRight) > 0;
  arrow(kit, sites.right, rightX, y, kArrowSize, kRight, kit.colour(sites.rightColour, rightRunning ? kColourRunning : kColourIdle));
  stepArrowTimers(pool);
}

}  // namespace kamata::ui::menu::kit::ext::vs
