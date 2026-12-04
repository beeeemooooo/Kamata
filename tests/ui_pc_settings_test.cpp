// The settings menu's drawing layer (src/ui/pc_settings/draw.h) over made-up fonts: each call lands in the frame as the layer builder reads it (the primitive, its arguments in the game's order, the text in the
// frame's pool, the fill's rectangle in `extra`), a call's `index` counts per primitive and site, the information line advances by its glyphs' advances and breaks at spaces, and the anchor applies to the calls after it.
#include <cstdio>
#include <string>

#include "check.h"
#include "ui/pc_settings/draw.h"

int g_failures = 0;

namespace {

using namespace kamata;
using ui::pc_settings::Canvas;
using view::MenuCall;
using view::MenuPrimitive;

std::string poolText(const view::MenuCallFrame& frame, std::uint32_t word) {
  const std::size_t at = word & 0x3FFFFFFFu;
  return std::string(frame.textPool.data() + at);
}

// A made-up information font: the glyph of a character is its code less 0x20 plus 100, every glyph 10 wide but the space's (6).
ui::pc_settings::InfoFont infoFont() {
  ui::pc_settings::InfoFont font;
  for (std::uint32_t i = 0; i < ui::pc_settings::kCharacters; ++i) font.glyph[i] = static_cast<std::uint16_t>(100 + i);
  font.advance.assign(100 + ui::pc_settings::kCharacters, 10);
  font.advance[100] = 6;
  return font;
}

void textAndShadow() {
  view::MenuCallFrame frame;
  Canvas canvas(frame);
  canvas.text(7, 48, 46, "Refresh", 0x80808080u);
  canvas.textShadow(3, 10, 20, "OK", 0x80000000u, 0x80808080u);
  CHECK(frame.calls.size() == 3);
  const MenuCall& plain = frame.calls[0];
  CHECK(plain.primitive == MenuPrimitive::Text && plain.ints[0] == 7 && plain.ints[1] == 48 && plain.ints[2] == 46 && plain.ints[4] == 0x80808080u);
  CHECK((plain.ints[3] >> 30) == 1 && poolText(frame, plain.ints[3]) == "Refresh");   // runtime text (bit 30), found in the pool
  CHECK(frame.calls[1].primitive == MenuPrimitive::Text && frame.calls[1].ints[4] == 0x80000000u && frame.calls[1].ints[1] == 10 && frame.calls[1].ints[2] == 20);   // the shadow first
  CHECK(frame.calls[2].ints[4] == 0x80808080u && frame.calls[2].ints[1] == 12 && frame.calls[2].ints[2] == 22);                                                    // then the text, two right and down
  CHECK(frame.calls[1].ints[3] == frame.calls[2].ints[3] && poolText(frame, frame.calls[1].ints[3]) == "OK");                                                       // one copy of the string
  CHECK(frame.calls[1].index == 0 && frame.calls[0].index == 0 && frame.calls[2].index == 1 && frame.calls[1].site != frame.calls[2].site);   // the shadow's own site; the text shares the plain run's site, so it is its second
}

void indexCountsPerSite() {
  view::MenuCallFrame frame;
  Canvas canvas(frame);
  canvas.text(0, 0, 0, "a", 0);
  canvas.text(0, 0, 0, "b", 0);
  canvas.fill(1, 2, 3, 4, 0x80FFFFFFu);
  canvas.text(0, 0, 0, "c", 0);
  CHECK(frame.calls[0].index == 0 && frame.calls[1].index == 1 && frame.calls[2].index == 0 && frame.calls[3].index == 2);
  CHECK(frame.calls[0].site == frame.calls[3].site && frame.calls[2].site != frame.calls[0].site);
}

void spriteFillLine() {
  view::MenuCallFrame frame;
  Canvas canvas(frame);
  canvas.sprite(0x34, 0, 100);
  canvas.fill(5, 6, 7, 8, 0x80102030u, 3);
  canvas.line(0, 10, 640, 10, 0x7FFFFFFFu);
  canvas.line(1, 2, 3, 4, 0x11u, 0x22u, 9);
  const MenuCall& sprite = frame.calls[0];
  CHECK(sprite.primitive == MenuPrimitive::Sprite && sprite.ints[0] == 0x34 && sprite.ints[1] == 0 && sprite.ints[2] == 100 && sprite.ints[3] == 0xFFFFFFu && sprite.ints[4] == 1 && sprite.ints[5] == 0x80808080u);
  const MenuCall& fill = frame.calls[1];
  CHECK(fill.primitive == MenuPrimitive::Fill && fill.ints[1] == 0x80102030u && fill.ints[2] == 3 && fill.ints[3] == 1);
  CHECK(fill.extra[0] == 5 && fill.extra[1] == 6 && fill.extra[2] == 7 && fill.extra[3] == 8);
  const MenuCall& line = frame.calls[2];
  CHECK(line.primitive == MenuPrimitive::GradientLine && line.ints[0] == 0 && line.ints[1] == 10 && line.ints[2] == 640 && line.ints[3] == 10 && line.ints[4] == 0x7FFFFFFFu && line.ints[5] == 0x7FFFFFFFu && line.ints[6] == 0xFFFFFFu);
  CHECK(frame.calls[3].ints[4] == 0x11u && frame.calls[3].ints[5] == 0x22u && frame.calls[3].ints[6] == 9);
}

void negativeCoordinatesAndAnchor() {
  view::MenuCallFrame frame;
  Canvas canvas(frame);
  canvas.text(0, -8, 5, "x", 0);
  canvas.anchor(view::MenuAnchor::Right);
  canvas.text(0, 0, 0, "y", 0);
  canvas.anchor(view::MenuAnchor::Default);
  canvas.text(0, 0, 0, "z", 0);
  CHECK((frame.calls[0].ints[1] & 0xFFFF) == 0xFFF8);   // the builder reads the low 16 bits as signed
  CHECK(frame.calls[0].anchor == view::MenuAnchor::Default && frame.calls[1].anchor == view::MenuAnchor::Right && frame.calls[2].anchor == view::MenuAnchor::Default);
}

void infoLine() {
  const ui::pc_settings::InfoFont font = infoFont();
  view::MenuCallFrame frame;
  Canvas canvas(frame);
  CHECK(ui::pc_settings::infoTextWidth(font, "a b") == 10 + 6 + 10);
  const int end = canvas.infoText(font, 30, 374, "Hi x", 0x7F000000u);
  CHECK(end == 30 + 10 + 10 + 6 + 10);
  CHECK(frame.calls.size() == 4);
  CHECK(frame.calls[0].primitive == MenuPrimitive::InfoGlyph && frame.calls[0].ints[0] == 100 + ('H' - 0x20) && frame.calls[0].ints[1] == 30 && frame.calls[0].ints[2] == 374 && frame.calls[0].ints[3] == 0x7F000000u);
  CHECK(frame.calls[1].ints[1] == 40 && frame.calls[2].ints[0] == 100 && frame.calls[2].ints[1] == 50);   // the space is the table's glyph 100 and 6 wide
  CHECK(frame.calls[3].ints[1] == 56);
}

void infoParagraphLines() {
  const ui::pc_settings::InfoFont font = infoFont();
  view::MenuCallFrame frame;
  Canvas canvas(frame);
  // "aaa bbb ccc": a word is 30 wide, a space 6: two words are 66, three 102, so a width of 70 breaks before "ccc".
  const int lines = canvas.infoParagraph(font, 0, 100, 70, 18, "aaa bbb ccc", 0);
  CHECK(lines == 2);
  CHECK(frame.calls.size() == 10);   // "aaa bbb" is 7 glyphs, "ccc" 3: the space at the break draws nothing
  CHECK(frame.calls[0].ints[2] == 100 && frame.calls[6].ints[2] == 100 && frame.calls[7].ints[2] == 118 && frame.calls[7].ints[1] == 0);
  view::MenuCallFrame wide;
  Canvas canvasWide(wide);
  CHECK(canvasWide.infoParagraph(font, 0, 0, 10, 18, "  toolongword x", 0) == 2);   // a word wider than the width stands alone; leading spaces are dropped
  CHECK(wide.calls[0].ints[0] == 100 + ('t' - 0x20) && wide.calls.size() == 11 + 1);
  CHECK(canvasWide.infoParagraph(font, 0, 0, 100, 18, "", 0) == 0);
}

void fontWidth() {
  ui::pc_settings::FontAdvance advance{};
  advance['a' - 0x20] = 7;
  advance[' ' - 0x20] = 3;
  CHECK(ui::pc_settings::textWidth(advance, "a a") == 17);
  CHECK(ui::pc_settings::textWidth(advance, "a\x01\xFF") == 7);   // a code outside the font draws nothing
}

}  // namespace

int main() {
  textAndShadow();
  indexCountsPerSite();
  spriteFillLine();
  negativeCoordinatesAndAnchor();
  infoLine();
  infoParagraphLines();
  fontWidth();
  if (g_failures != 0) std::printf("%d failure(s)\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
