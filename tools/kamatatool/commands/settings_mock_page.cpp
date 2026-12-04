#include "commands/settings_mock_page.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace kamata::tool {
namespace {

using ui::pc_settings::Canvas;
using ui::pc_settings::colour;
using ui::pc_settings::Colour;

// The game's Options page, measured (ui/menu/kit/ext/options_list.cpp, screens/options_menu): the title at (14, 15) in font 0, the rows' text at x 48, the selected row between two lines a band of 25 apart that run the
// screen's width, the yellow bar (sprite 0x34) at the left end of the first line and the arrow (0x35) after the row's text, the information panel (sprite 0x1B, which holds the button strip's bar too) over the lower part.
// Fonts (the table of docs/status/settings/s0.md): the game's title font 0 for the title (its capital R is drawn like an A at this size, so it holds no label with one); font 7, which has a plain R, for the rows; the strip's font 3.
constexpr int kTitleFont = 0, kRowFont = 7, kTabFont = 3, kHintFont = 3;
constexpr int kTitleX = 14, kTitleY = 15, kRowX = 48, kFirstRowY = 46, kRowStep = 36, kBand = 25, kLineAbove = 4;
constexpr int kBarSprite = 0x34, kArrowSprite = 0x35, kPanelSprite = 0x1B;
constexpr int kScreenWidth = 640;
// The information line: where the game types it (`info_line.cpp`: the pen's start and the right margin), its lines 18 apart, in black.
constexpr int kInfoX = 0x1E, kInfoY = 0x176, kInfoLine = 0x12, kInfoWidth = 0x25F - 0x1E;
constexpr Colour kWhite = colour(0x80, 0x80, 0x80), kGrey = colour(0x3C, 0x3C, 0x3C);
constexpr Colour kLine = colour(0xFF, 0xFF, 0xFF, 0x7F);
constexpr Colour kInfoInk = colour(0, 0, 0, 0x7F);
// The hint strip's static look (`hint_strip.cpp`: tint, line colour) and places.
constexpr Colour kHintTint = colour(0x18, 0x18, 0x18), kHintLine = colour(0, 0, 0);
constexpr int kHintSpriteY = 0x1A7, kHintTextY = 0x1A8, kHintLineTop = 0x1A6, kHintLineBottom = 0x1B4, kGlyphStep = 15;

struct Choice {
  std::string_view text;
  bool chosen;
};
struct Row {
  std::string_view label;
  std::vector<Choice> choices;   // empty: a slider
};

int widthOf(const MockPageArt& art, int font, std::string_view text) { return ui::pc_settings::textWidth(art.layerArt.fonts[static_cast<std::size_t>(font)].advance, text); }

// A row of values: the chosen one white, the others grey, two spaces apart. Returns the pen's x after the last.
int drawChoices(Canvas& canvas, const MockPageArt& art, int x, int y, const std::vector<Choice>& choices) {
  const int gap = widthOf(art, kRowFont, "  ");
  for (const Choice& c : choices) {
    canvas.text(kRowFont, x, y, c.text, c.chosen ? kWhite : kGrey);
    x += widthOf(art, kRowFont, c.text) + gap;
  }
  return x - gap;
}

// The slider: a track, the filled part up to `value` of `maximum`, and the value after it.
int drawSlider(Canvas& canvas, const MockPageArt& art, int x, int y, int value, int maximum, std::string_view number) {
  constexpr int kTrack = 160, kTrackY = 9;
  const int knob = x + kTrack * value / maximum;
  canvas.line(x, y + kTrackY, x + kTrack, y + kTrackY, kGrey);
  canvas.line(x, y + kTrackY, knob, y + kTrackY, kWhite);
  canvas.fill(knob - 2, y + kTrackY - 6, 5, 13, kWhite, 1);
  canvas.text(kRowFont, x + kTrack + 14, y, number, kWhite);
  return x + kTrack + 14 + widthOf(art, kRowFont, number);
}

void drawTabs(Canvas& canvas, const MockPageArt& art, int selected) {
  constexpr std::string_view kTabs[] = {"Display", "Graphics", "Controls", "Other"};
  constexpr int kGap = 22;
  int total = -kGap;
  for (const std::string_view tab : kTabs) total += widthOf(art, kTabFont, tab) + kGap;
  int x = kScreenWidth - 20 - total;
  for (int i = 0; i < 4; ++i) {
    canvas.text(kTabFont, x, kTitleY + 2, kTabs[i], i == selected ? kWhite : kGrey);
    if (i == selected) canvas.line(x, kTitleY + 21, x + widthOf(art, kTabFont, kTabs[i]), kTitleY + 21, kWhite);
    x += widthOf(art, kTabFont, kTabs[i]) + kGap;
  }
}

// The strip's button glyphs and texts, from the game's strip: a group of glyph sprites (`glyphs` of them, 15 apart) and its text, a separator line (two columns) before each group but the first. Returns the next x.
int drawHint(Canvas& canvas, const MockPageArt& art, int x, std::initializer_list<std::uint32_t> glyphs, std::string_view text) {
  for (const std::uint32_t id : glyphs) {
    canvas.sprite(static_cast<int>(id), x, kHintSpriteY, kHintTint);
    x += kGlyphStep;
  }
  x += glyphs.size() > 1 ? 5 : 1;   // the game's text starts 50 from a group of three glyphs and 16 from a single one
  canvas.text(kHintFont, x, kHintTextY, text, kHintTint);
  return x + widthOf(art, kHintFont, text) + 14;
}

void drawHintStrip(Canvas& canvas, const MockPageArt& art) {
  const auto& ids = art.hintSprites;
  int x = 46;
  x = drawHint(canvas, art, x, {ids[2], ids[8], ids[3]}, "Select");   // up, dot, down (the game's kind 1 of the strip)
  const auto separator = [&](int at) {
    canvas.line(at, kHintLineTop, at, kHintLineBottom, kHintLine);
    canvas.line(at + 1, kHintLineTop, at + 1, kHintLineBottom, kHintLine);
  };
  separator(x - 8);
  x += 4;
  x = drawHint(canvas, art, x, {ids[1], ids[8], ids[0]}, "Change");   // left, dot, right (kind 0)
  separator(x - 8);
  x += 4;
  x = drawHint(canvas, art, x, {ids[5]}, "OK");
  separator(x - 8);
  x += 4;
  drawHint(canvas, art, x, {ids[4]}, "Back");
}

}  // namespace

void drawMockSettingsPage(Canvas& canvas, const MockPageArt& art) {
  // The menus' calls link into one chain that is drawn last in, first out, and pieces of one depth lie in the order they were made, the first on top: so what lies over the panel is made before it, and the panel
  // (the game's picture, `MenuKit::picture`: the strip, then the panel sprite) is the last thing drawn. The anchors say where each piece goes on a screen wider than 4:3, as the game's Options page ends up with them.
  canvas.anchor(view::MenuAnchor::Left);
  canvas.text(kTitleFont, kTitleX, kTitleY, "PC SETTINGS", kWhite);
  canvas.anchor(view::MenuAnchor::Right);
  drawTabs(canvas, art, 0);
  canvas.anchor(view::MenuAnchor::Left);

  const std::vector<Row> rows = {
      {"Screen", {{"Full screen", true}, {"Window", false}}},
      {"Resolution", {{"1920 x 1080", true}}},
      {"Refresh", {{"Follow display", true}}},
      {"VRR", {{"On", true}, {"Off", false}}},
      {"Draw distance", {}},
      {"Anti-aliasing", {{"TAA", true}, {"DLAA", false}, {"FSR", false}}},
      {"Ray-traced shadows", {{"On", true}, {"Off", false}}},
  };
  constexpr int kSelected = 1;
  int labelWidth = 0;
  for (const Row& row : rows) labelWidth = std::max(labelWidth, widthOf(art, kRowFont, row.label));
  const int valueX = kRowX + labelWidth + 36;
  for (std::size_t i = 0; i < rows.size(); ++i) {
    const int y = kFirstRowY + static_cast<int>(i) * kRowStep;
    const bool selected = static_cast<int>(i) == kSelected;
    canvas.text(kRowFont, kRowX, y, rows[i].label, kWhite);
    const int end = rows[i].choices.empty() ? drawSlider(canvas, art, valueX, y, 4, 16, "4") : drawChoices(canvas, art, valueX, y, rows[i].choices);
    if (selected) {
      const int lineA = y - kLineAbove;
      canvas.anchor(view::MenuAnchor::Stretch);
      canvas.line(0, lineA, kScreenWidth, lineA, kLine);
      canvas.line(0, lineA + kBand, kScreenWidth, lineA + kBand, kLine);
      canvas.anchor(view::MenuAnchor::Left);
      canvas.sprite(kBarSprite, 0, lineA);
      canvas.sprite(kArrowSprite, end + 10, lineA);
    }
  }
  canvas.anchor(view::MenuAnchor::Default);
  canvas.infoParagraph(art.info, kInfoX, kInfoY, kInfoWidth, kInfoLine, "Switch the display to this resolution while the game is full screen.", kInfoInk);
  drawHintStrip(canvas, art);
  canvas.sprite(kPanelSprite, 0, 0);
}

}  // namespace kamata::tool
