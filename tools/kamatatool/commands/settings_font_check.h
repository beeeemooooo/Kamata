#pragma once
// The font check of the settings menu's piece S0 (docs/status/settings/s0.md): for each font the menus load, and for the information line's glyph sheet, which of a set of characters the picture draws (the character's
// cell holds ink). Read from the user's disc art only; nothing is drawn.
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "assets/executable_image.h"
#include "assets/menu/menu_art.h"
#include "render/menu/menu_layer_art.h"
#include "ui/pc_settings/draw.h"

namespace kamata::tool {

// One font of the text routine (a descriptor of the executable's table) or the information line's glyph sheet (`descriptor` -1).
struct FontCheckRow {
  int descriptor = 0;
  int cellWidth = 0, cellHeight = 0;
  int pictures = 0;                 // how many pictures (sources) write at least one of the font's glyph cells
  std::string drawn, missing;       // the characters of the set whose cell holds ink, and those whose cell is empty (in the set's order, a space between none)
  int lowerCase = 0, upperCase = 0; // how many of 'a'..'z' and 'A'..'Z' have ink
  int lowerDistinct = 0;            // how many lower case letters have a cell that differs from their capital's (a font whose small letters are its capitals has 0)
  int inkOfSpace = 0;               // the ink in the space's cell (0 for a sound reading of the picture)
};

// The characters the menu's labels use.
inline constexpr std::string_view kCheckedCharacters = " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.,:;%-/()'!?";   // (the `x` of "1920 x 1080" is the lower case one)

// The rows for the fonts with a picture (in descriptor order), then the information line's glyph sheet (sprite 0's picture and `info`'s glyph table).
std::vector<FontCheckRow> checkFonts(const assets::MenuArt& art, const render::menu::MenuLayerArt& layerArt, const ui::pc_settings::InfoFont& info);

// The information line's glyph table and advances from the executable (0x32B1E8 and 0x307330). False, with the reason, when the executable does not hold them.
bool readInfoFont(const assets::ExecutableImage& image, ui::pc_settings::InfoFont& font, std::string& error);

// The table as markdown, one row a font.
std::string fontCheckMarkdown(const std::vector<FontCheckRow>& rows);

}  // namespace kamata::tool
