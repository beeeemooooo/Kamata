// What the records pages draw alike (records_page_parts.h). Sites are the return addresses of the original's calls (jal address plus 8; checked against walks W17 to W20).
#include "ui/menu/screens/records_report/records_page_parts.h"

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/race_helpers.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::records_report {

namespace u1b = kit::ext::u1b;
using Arg = u1b::FormatArg;

namespace {
constexpr std::uint32_t kTimeFormat = 0x32D920, kDuelNames = 0x32EA00, kDuelNameFormat = 0x334248;
}  // namespace

std::int32_t pageFade(MenuKit& kit) { return std::min(asInt(kit.word(word::kTimer20)), asInt(kit.word(word::kCounter))); }

void shadowText(MenuKit& kit, int font, Site colourA, Site colourB, Site text, int x, int y, std::uint32_t ref, int frontColour) {
  const std::uint32_t front = kit.colour(colourA, frontColour);
  const std::uint32_t back = kit.colour(colourB, kColourShadowBack);
  kit.textShadow(text, font, x, y, ref, front, back);
}

void scanLines(MenuKit& kit, std::int32_t course) {
  kit::ext::race::helper(kit, 0x2778B4, 0x25A110, {0xF6, 0xA8, 0x1A3, 0xCE});
  for (int y = 0; y < 0x1C0; y += 4) {
    const std::uint32_t a = kit.colour(0x2778C0, 0x80), b = kit.colour(0x2778CC, 0x80);
    gradientLine(kit, 0x2778F0, 0, y, 0x280, y, a, b, 0xFFFFFF);
  }
  if (course > -1) {   // the course's picture at the lower left (the pages with a course pass it), drawn as the results page does (screens/results_gp_round)
    kit.sprite(0x277978, course % 7 + 0x22, 0xE0, 0x46, 0xFFFFFF, 1, (0x33u << 24) | 0x808080u);
    const std::uint32_t slot = kit::ext::race::kSendCourse0 + 4 * static_cast<std::uint32_t>(course % 7 + 7);
    kit::ext::race::send(kit, 0x2779B4, slot);
    kit::ext::race::send(kit, 0x2779DC, slot);
  }
  const std::uint32_t wash = kit.colour(0x277C7C, 0x81);
  kit.fill(0x277C94, 0x1D6AC90, 0, 0, 0x280, 0x1C0, wash, 0xFFFFFF, 1);
  // The fifth argument is 0: ten columns by eight rows of dim tiles whose picture turns with the frame (the game's truncating remainder).
  const std::int32_t half = asInt(kit.word(word::kFrame)) / 2;
  for (int column = 0; column < 10; ++column) {
    for (int tile = 0; tile < 8; ++tile) {
      const std::int32_t sum = half + column * 10 + tile;
      const std::int32_t rounded = sum >= 0 ? sum : sum + 3;
      kit.sprite(0x277D1C, sum + (rounded >> 2) * -4 + 0x74, column << 6, tile << 6, 0xFFFFFF, 1, 0x80808080);
    }
  }
}

void layersSave(MenuKit& kit, const LayerSites& layers) {
  for (std::size_t layer = 0; layer < layers.colours.size(); ++layer) kit.colourSave(layers.save[layer], layers.firstSlot + static_cast<int>(layer), layers.colours[layer]);
}

void layersRestore(MenuKit& kit, const LayerSites& layers) {
  for (std::size_t layer = 0; layer < layers.colours.size(); ++layer) kit.colourRestore(layers.restore[layer], layers.firstSlot + static_cast<int>(layer), layers.colours[layer]);
}

void fadeLayer(MenuKit& kit, Site fadeSite, Site gaugeSite, int colour, std::int32_t fade) {
  kit.colourFade(fadeSite, colour, fadeStep(127.0f - kit.gauge(gaugeSite, fade, 0x12, 0x7F)));
}

void layersFade(MenuKit& kit, const LayerSites& layers, std::int32_t fade) {
  for (std::size_t layer = 0; layer < layers.colours.size(); ++layer) fadeLayer(kit, layers.fade[layer], layers.gauge[layer], layers.colours[layer], fade);
}

void arrowsFade(MenuKit& kit, const ArrowSites& sites) {
  constexpr int kArrow = 0xF3, kRule = 0xFB;
  const std::int32_t counter = asInt(kit.word(word::kCounter));
  kit.colourSave(sites.save[0], 1, kArrow);
  kit.colourSave(sites.save[1], 2, kRule);
  fadeLayer(kit, sites.fade[0], sites.gauge[0], kArrow, counter);
  fadeLayer(kit, sites.fade[1], sites.gauge[1], kRule, counter);
}

void arrowsDraw(MenuKit& kit, const ArrowSites& sites) {
  constexpr int kArrow = 0xF3, kRule = 0xFB;
  int x = 0x10C, y = 0x120;
  for (int i = 0; i < 2; ++i) {
    const std::uint32_t first = kit.colour(sites.first, kRule);
    kit.sprite(sites.firstSprite, 0x3A + i, x, 0x126, 0xFFFFFF, 1, first);
    const std::uint32_t second = kit.colour(sites.second, kRule);
    kit.sprite(sites.secondSprite, 0x39, x - 6, 0x120, 0xFFFFFF, 1, second);
    const std::uint32_t a = kit.colour(sites.ruleA, kArrow), b = kit.colour(sites.ruleB, kArrow);
    gradientLine(kit, sites.rule, 0x113, y, 0x218, y, a, b, 0xFFFFFF);
    x += 0x105;
    y += 0x16;
  }
  const std::uint32_t more = kit.colour(sites.more, kRule);
  kit.text(sites.moreText, 5, 0x17C, 0x126, exeText(kMoreFormat), more);
  kit.colourRestore(sites.restore[0], 1, kArrow);
  kit.colourRestore(sites.restore[1], 2, kRule);
}

std::uint32_t timeText(MenuKit& kit, Site site, std::int32_t milliseconds) {
  timeFormat(kit, site, milliseconds);
  const std::int32_t whole = milliseconds / 1000, rest = milliseconds % 1000;
  return u1b::bufferText(kit.context().frame, kTimeFormat, {Arg::number(whole / 60), Arg::number(whole % 60), Arg::number(rest)});
}

std::uint32_t className(MenuKit& kit, std::uint32_t index) {
  return u1b::bufferText(kit.context().frame, kClassFormat, {Arg::text(exeText(kit.exeWord(kClassNames + index * 4)))});
}

std::uint32_t courseName(MenuKit& kit, std::uint32_t course) {
  return u1b::bufferText(kit.context().frame, kItemFormat, {Arg::text(exeText(kCourseNames + course * 0x24))});
}

std::uint32_t duelName(MenuKit& kit, std::uint32_t id) {
  auto& frame = kit.context().frame;
  if (id == 4) return u1b::bufferText(frame, kItemFormat, {Arg::text(stackCopyOfExeText(kDuelNames + 0x40))});
  return u1b::bufferText(frame, kDuelNameFormat, {Arg::text(stackCopyOfExeText(kDuelNames + id * 16))});
}

}  // namespace kamata::ui::menu::records_report
