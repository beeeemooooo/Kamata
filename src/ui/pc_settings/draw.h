#pragma once
// Kamata's own drawing layer for the PC settings menu (docs/SETTINGS_PLAN.md 2.1, piece S0): it appends to a `view::MenuCallFrame` the same calls the game's screens make (a text run, a sprite, a fill, a line, one glyph
// of the information line), but with our own strings and no game site or game text id. The layer builder (render/menu) turns them into the picture exactly as it does the game's menus; nothing here knows the game's
// functions or addresses, and nothing here is settings logic. It is a thin, plain-data layer over `view` and `core` only.
//
// What a caller must give from the game's art: the font number (a descriptor of the menus' fonts, as the text routine takes it), a sprite index of the menus' sprite table, and, for the information line, the
// character-to-glyph table and the glyph advances (`InfoFont`, read from the executable by the caller).
//
// Colours are the game's words, `red | green << 8 | blue << 16 | alpha << 24`. A textured call (a text run, a sprite, an information glyph) multiplies the texel by the colour with 0x80 as one; an untextured call (a
// fill, a line) takes red, green and blue as 8-bit values; the alpha is on the game's 0x80 scale in both (0x80 opaque).
#include <array>
#include <cstdint>
#include <map>
#include <string_view>
#include <utility>
#include <vector>

#include "view/menu_calls.h"

namespace kamata::ui::pc_settings {

using Colour = std::uint32_t;

constexpr Colour colour(std::uint32_t red, std::uint32_t green, std::uint32_t blue, std::uint32_t alpha = 0x80) { return (red & 0xFF) | ((green & 0xFF) << 8) | ((blue & 0xFF) << 16) | ((alpha & 0xFF) << 24); }

inline constexpr std::uint32_t kFirstCharacter = 0x20, kCharacters = 0x60;   // the fonts hold the characters 0x20 to 0x7F
inline constexpr std::uint32_t kNearest = 0xFFFFFF;                          // the depth the game's own sprites and lines draw at (the nearest)

// The advances of a menu font by character - 0x20 (`render::menu::MenuFontArt::advance`).
using FontAdvance = std::array<std::uint8_t, kCharacters>;
// How far a text run's pen travels: the sum of the advances of its characters (characters outside 0x20 to 0x7F count nothing, as they draw nothing).
int textWidth(const FontAdvance& advance, std::string_view text);

// The information line's glyphs (the game's `0x2508A8`): a character's glyph index by character - 0x20 (the executable's table at 0x32B1E8, the low halfword of each entry) and each glyph's advance (the halfwords at
// 0x307330). `advance` shorter than a glyph index gives the glyph's own cell, 16.
struct InfoFont {
  std::array<std::uint16_t, kCharacters> glyph{};
  std::vector<std::uint16_t> advance;
};
inline constexpr int kInfoCell = 16;   // a glyph's cell, in chip pixels
// How far the information line's pen travels over `text` (a character the table does not hold counts as a space).
int infoTextWidth(const InfoFont& font, std::string_view text);

// Appends calls to a frame, in order. The frame is the caller's and outlives the canvas. Coordinates are the chip's own (a 640 by 448 screen); the layer builder places them on the output's width by the anchor.
class Canvas {
 public:
  explicit Canvas(view::MenuCallFrame& frame) : frame_(frame) {}

  // The anchor of the calls made after this one (`view::MenuAnchor`): where the builder puts them on a screen wider than 4:3. `Default` leaves it to the builder.
  void anchor(view::MenuAnchor anchor) { anchor_ = anchor; }

  // One text run (the game's `0x250458`): `font`, the left of the first character and the top of the line.
  void text(int font, int x, int y, std::string_view text, Colour colour);
  // The same with a shadow, as the game draws it (`0x250720`): the text in `shadow` first, then in `colour` two pixels right and down.
  void textShadow(int font, int x, int y, std::string_view text, Colour shadow, Colour colour);
  // One sprite of the menus' sprite table (`0x24C0D8`) at (x, y), tinted by `tint`, alpha blended.
  void sprite(int sprite, int x, int y, Colour tint = colour(0x80, 0x80, 0x80), std::uint32_t depth = kNearest);
  // A filled rectangle (`0x2599F0`), alpha blended; `depth` orders it against other pieces (a smaller depth lies under a larger one).
  void fill(int x, int y, int width, int height, Colour colour, std::uint32_t depth = 0);
  // A straight line from (x0, y0) to (x1, y1) with a colour at each end (`0x259920`); an axis-aligned line of one colour is one pixel thick.
  void line(int x0, int y0, int x1, int y1, Colour from, Colour to, std::uint32_t depth = kNearest);
  void line(int x0, int y0, int x1, int y1, Colour colour, std::uint32_t depth = kNearest) { line(x0, y0, x1, y1, colour, colour, depth); }
  // A line of the information panel's text (mixed case): one glyph a character from (x, y), advancing by the glyph's advance as the game's typed line does. Returns the pen's x after the last glyph.
  int infoText(const InfoFont& font, int x, int y, std::string_view text, Colour colour);
  // The same, broken into lines at spaces so that none runs past `x + width` (a word wider than the width stands alone on its line); each line `lineHeight` below the one before. Returns the number of lines drawn.
  int infoParagraph(const InfoFont& font, int x, int y, int width, int lineHeight, std::string_view text, Colour colour);

 private:
  view::MenuCall& append(view::MenuPrimitive primitive, std::uint32_t site, std::initializer_list<std::uint32_t> ints);
  std::uint32_t pooled(std::string_view text);

  view::MenuCallFrame& frame_;
  view::MenuAnchor anchor_ = view::MenuAnchor::Default;
  std::map<std::pair<std::uint8_t, std::uint32_t>, std::uint16_t> counts_;   // calls made so far by (primitive, site): a call's `index`
};

}  // namespace kamata::ui::pc_settings
