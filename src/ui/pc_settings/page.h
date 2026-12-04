#pragma once
// The PC settings menu's page (docs/SETTINGS_PLAN.md 2.1, piece S3): what is on the screen as plain data (`PageView`), and `drawPage`, which lays it out like the game's Options page and appends its calls to a
// `Canvas` (draw.h). The layout is the one S0 measured from the Options page (docs/status/settings/s0.md): the title at the top left, the page tabs at the top right, rows 36 chip pixels apart, the selected row between two
// white lines with the yellow bar and the arrow, the information panel with one line about the row, and the button hints. Fonts: 7 for rows (plain capitals), 0 for the title, 3 for tabs and hints, the information line's
// glyph sheet for the panel. No settings logic, no game address: the host fills a `PageView` from its rows and the live side gives the art's metrics.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "ui/pc_settings/draw.h"

namespace kamata::ui::pc_settings {

// One row of the page.
struct PageRow {
  std::string label;
  // The values the row offers, by label, and which one is chosen (-1: none matches the file's text, `custom` is shown instead). A slider row (`slider`) shows its chosen value on a track by `chosen` of `choices.size()`.
  std::vector<std::string> choices;
  int chosen = -1;
  std::string custom;           // the file's own text, shown when no choice matches it
  bool slider = false;
  bool greyed = false;          // the row cannot be used on this machine (no ray queries): drawn dim
  std::string note;             // a short word at the row's right ("after restart", "set by the command line"); empty: none
};

struct PageView {
  std::string title;
  std::vector<std::string> tabs;
  int tab = 0;
  std::vector<PageRow> rows;
  int selected = 0;
  std::string info;             // the information line for the selected row (mixed case)
};

// The art's sizes the layout needs: the advance of each font the page uses (by descriptor), the information line's glyphs, and the sprite ids of the hint strip's button glyphs (the executable's table at 0x316B00, row 0).
inline constexpr int kPageFonts = 12;
struct PageMetrics {
  std::array<FontAdvance, kPageFonts> font{};
  InfoFont info;
  std::array<std::uint32_t, 9> hintSprites{};
};

// Appends the page's calls, in the order the layer builder wants them (what lies over the panel is made first; the dimming of the picture under the menu is the last call, which draws first). Chip coordinates, a 640 by 448 screen.
void drawPage(Canvas& canvas, const PageView& page, const PageMetrics& metrics);

}  // namespace kamata::ui::pc_settings
