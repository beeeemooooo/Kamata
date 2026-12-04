#include "ui/pc_settings/page.h"

#include <algorithm>
#include <initializer_list>
#include <string_view>

namespace kamata::ui::pc_settings {

namespace {

// The game's Options page, measured (docs/status/settings/s0.md, tools' mock page): the title at (14, 15) in font 0, the rows' text at x 48 from y 46 and 36 apart, the selected row between two lines a band of 25 apart that
// run the screen's width, the yellow bar (sprite 0x34) at the left end of the first line and the arrow (0x35) after the row's value, the information panel (sprite 0x1B, which holds the button strip's bar too) over the
// lower part of the screen.
constexpr int kTitleFont = 0, kRowFont = 7, kTabFont = 3, kHintFont = 3;
constexpr int kTitleX = 14, kTitleY = 15, kRowX = 48, kFirstRowY = 46, kRowStep = 36, kBand = 25, kLineAbove = 4;
constexpr int kBarSprite = 0x34, kArrowSprite = 0x35, kPanelSprite = 0x1B;
constexpr int kScreenWidth = 640, kScreenHeight = 448, kRightEdge = 626;
constexpr int kInfoX = 0x1E, kInfoY = 0x176, kInfoLine = 0x12, kInfoWidth = 0x25F - 0x1E;
constexpr Colour kWhite = colour(0x80, 0x80, 0x80), kGrey = colour(0x3C, 0x3C, 0x3C), kDim = colour(0, 0, 0, 0x50);
constexpr Colour kLine = colour(0xFF, 0xFF, 0xFF, 0x7F);
constexpr Colour kInfoInk = colour(0, 0, 0, 0x7F);
constexpr Colour kHintTint = colour(0x18, 0x18, 0x18), kHintLine = colour(0, 0, 0);   // the strip's static look (`hint_strip.cpp`)
constexpr int kHintSpriteY = 0x1A7, kHintTextY = 0x1A8, kHintLineTop = 0x1A6, kHintLineBottom = 0x1B4, kGlyphStep = 15;
constexpr int kValueGap = 36, kNoteRoom = 8, kSliderTrack = 160, kSliderTrackY = 9;

int widthOf(const PageMetrics& metrics, int font, std::string_view text) { return textWidth(metrics.font[static_cast<std::size_t>(font)], text); }

Colour inkOf(const PageRow& row, bool bright) { return row.greyed || !bright ? kGrey : kWhite; }

// The slider: a track, the filled part up to the chosen value, and the value after it. Returns the pen's x after the value.
int drawSlider(Canvas& canvas, const PageMetrics& metrics, const PageRow& row, int x, int y) {
  const int steps = std::max<int>(1, static_cast<int>(row.choices.size()) - 1);
  const int knob = x + kSliderTrack * std::max(row.chosen, 0) / steps;
  const Colour ink = inkOf(row, true);
  canvas.line(x, y + kSliderTrackY, x + kSliderTrack, y + kSliderTrackY, kGrey);
  canvas.line(x, y + kSliderTrackY, knob, y + kSliderTrackY, ink);
  canvas.fill(knob - 2, y + kSliderTrackY - 6, 5, 13, ink, 1);
  const std::string& value = row.chosen >= 0 ? row.choices[static_cast<std::size_t>(row.chosen)] : row.custom;
  canvas.text(kRowFont, x + kSliderTrack + 14, y, value, ink);
  return x + kSliderTrack + 14 + widthOf(metrics, kRowFont, value);
}

// The row's values side by side, the chosen one white and the others grey, when they fit in `room`; else the chosen alone between "<" and ">". Returns the pen's x after the last.
int drawChoices(Canvas& canvas, const PageMetrics& metrics, const PageRow& row, int x, int y, int room) {
  const int gap = widthOf(metrics, kRowFont, "  ");
  if (row.chosen < 0) {   // the file holds a value the row does not offer: shown as it is written
    canvas.text(kRowFont, x, y, row.custom, inkOf(row, true));
    return x + widthOf(metrics, kRowFont, row.custom);
  }
  int total = -gap;
  for (const std::string& choice : row.choices) total += widthOf(metrics, kRowFont, choice) + gap;
  if (total <= room) {
    for (std::size_t i = 0; i < row.choices.size(); ++i) {
      canvas.text(kRowFont, x, y, row.choices[i], inkOf(row, static_cast<int>(i) == row.chosen));
      x += widthOf(metrics, kRowFont, row.choices[i]) + gap;
    }
    return x - gap;
  }
  const std::string& chosen = row.choices[static_cast<std::size_t>(row.chosen)];
  canvas.text(kRowFont, x, y, "<", kGrey);
  x += widthOf(metrics, kRowFont, "<") + 6;
  canvas.text(kRowFont, x, y, chosen, inkOf(row, true));
  x += widthOf(metrics, kRowFont, chosen) + 6;
  canvas.text(kRowFont, x, y, ">", kGrey);
  return x + widthOf(metrics, kRowFont, ">");
}

void drawTabs(Canvas& canvas, const PageMetrics& metrics, const PageView& page) {
  constexpr int kGap = 22;
  int total = -kGap;
  for (const std::string& tab : page.tabs) total += widthOf(metrics, kTabFont, tab) + kGap;
  int x = kScreenWidth - 20 - total;
  for (std::size_t i = 0; i < page.tabs.size(); ++i) {
    const bool current = static_cast<int>(i) == page.tab;
    const int width = widthOf(metrics, kTabFont, page.tabs[i]);
    canvas.text(kTabFont, x, kTitleY + 2, page.tabs[i], current ? kWhite : kGrey);
    if (current) canvas.line(x, kTitleY + 21, x + width, kTitleY + 21, kWhite);
    x += width + kGap;
  }
}

// The selected row's two lines, the yellow bar at the left and the arrow after the value (`end`).
void drawSelection(Canvas& canvas, int y, int end) {
  const int lineA = y - kLineAbove;
  canvas.anchor(view::MenuAnchor::Stretch);
  canvas.line(0, lineA, kScreenWidth, lineA, kLine);
  canvas.line(0, lineA + kBand, kScreenWidth, lineA + kBand, kLine);
  canvas.anchor(view::MenuAnchor::Left);
  canvas.sprite(kBarSprite, 0, lineA);
  canvas.sprite(kArrowSprite, end + 10, lineA);
}

void drawRows(Canvas& canvas, const PageMetrics& metrics, const PageView& page) {
  int labelWidth = 0;
  for (const PageRow& row : page.rows) labelWidth = std::max(labelWidth, widthOf(metrics, kRowFont, row.label));
  const int valueX = kRowX + labelWidth + kValueGap;
  for (std::size_t i = 0; i < page.rows.size(); ++i) {
    const PageRow& row = page.rows[i];
    const int y = kFirstRowY + static_cast<int>(i) * kRowStep;
    const int noteWidth = row.note.empty() ? 0 : widthOf(metrics, kHintFont, row.note) + kNoteRoom;
    canvas.anchor(view::MenuAnchor::Left);
    canvas.text(kRowFont, kRowX, y, row.label, row.greyed ? kGrey : kWhite);
    const int room = kRightEdge - valueX - noteWidth - 30;
    const int end = row.slider ? drawSlider(canvas, metrics, row, valueX, y) : drawChoices(canvas, metrics, row, valueX, y, room);
    if (!row.note.empty()) {
      canvas.anchor(view::MenuAnchor::Right);
      canvas.text(kHintFont, kRightEdge - noteWidth + kNoteRoom, y + 3, row.note, kGrey);
    }
    if (static_cast<int>(i) == page.selected) drawSelection(canvas, y, end);
  }
}

// The strip's button glyphs and its text: a group of glyph sprites (`glyphs` of them, 15 apart) and the text after it. Returns the next x.
int drawHint(Canvas& canvas, const PageMetrics& metrics, int x, std::initializer_list<std::uint32_t> glyphs, std::string_view text) {
  for (const std::uint32_t id : glyphs) {
    canvas.sprite(static_cast<int>(id), x, kHintSpriteY, kHintTint);
    x += kGlyphStep;
  }
  x += glyphs.size() > 1 ? 5 : 1;   // the game's text starts 50 from a group of three glyphs and 16 from a single one
  canvas.text(kHintFont, x, kHintTextY, text, kHintTint);
  return x + widthOf(metrics, kHintFont, text) + 14;
}

void drawSeparator(Canvas& canvas, int at) {
  canvas.line(at, kHintLineTop, at, kHintLineBottom, kHintLine);
  canvas.line(at + 1, kHintLineTop, at + 1, kHintLineBottom, kHintLine);
}

void drawHintStrip(Canvas& canvas, const PageMetrics& metrics) {
  const auto& ids = metrics.hintSprites;
  int x = 46;
  x = drawHint(canvas, metrics, x, {ids[2], ids[8], ids[3]}, "Select");   // up, dot, down (the game's kind 1 of the strip)
  drawSeparator(canvas, x - 8);
  x = drawHint(canvas, metrics, x + 4, {ids[1], ids[8], ids[0]}, "Change");   // left, dot, right (kind 0)
  drawSeparator(canvas, x - 8);
  x = drawHint(canvas, metrics, x + 4, {ids[5]}, "OK");
  drawSeparator(canvas, x - 8);
  x = drawHint(canvas, metrics, x + 4, {ids[4]}, "Back");
  drawSeparator(canvas, x - 8);
  drawHint(canvas, metrics, x + 4, {}, "L1 R1 Page");   // the pages (Q/E, Page Up/Down on the keyboard): the strip's sprites have no shoulder buttons, so in words
}

}  // namespace

void drawPage(Canvas& canvas, const PageView& page, const PageMetrics& metrics) {
  // The menus' calls link into one chain that is drawn last in, first out, and pieces of one depth lie in the order they were made, the first on top: so what lies over the panel is made before it, the panel (the strip,
  // then the panel sprite) after, and the dimming of the picture under the menu last of all, which draws first. The anchors say where each piece goes on a screen wider than 4:3, as the game's Options page has them.
  canvas.anchor(view::MenuAnchor::Left);
  canvas.text(kTitleFont, kTitleX, kTitleY, page.title, kWhite);
  canvas.anchor(view::MenuAnchor::Right);
  drawTabs(canvas, metrics, page);
  drawRows(canvas, metrics, page);
  canvas.anchor(view::MenuAnchor::Default);
  canvas.infoParagraph(metrics.info, kInfoX, kInfoY, kInfoWidth, kInfoLine, page.info, kInfoInk);
  drawHintStrip(canvas, metrics);
  canvas.sprite(kPanelSprite, 0, 0);
  canvas.anchor(view::MenuAnchor::Stretch);
  canvas.fill(0, 0, kScreenWidth, kScreenHeight, kDim, 0);
}

}  // namespace kamata::ui::pc_settings
