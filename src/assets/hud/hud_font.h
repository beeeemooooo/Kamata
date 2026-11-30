#pragma once
// The fonts of the HUD's text routine (`0x250458`, docs/formats/HUD.md): glyphs are cells of a grid on a picture of the common sheet, found by character, with a width of advance each.
// The tables are the executable's (read at load): per font a texture register and the grid's corner, per font slot the cell's size, cells to a row and an advance for each of 0x60
// characters from the space on.
#include <array>
#include <cstdint>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets {

constexpr std::uint32_t kFontCharacters = 0x60;   // the characters from 0x20 a font has an advance for

// The font of the first-lap sign's text (hud.md 9.5).
constexpr std::int32_t kSignFont = 0x10;
// The font of the rival's name on the lap and gain signs (`0x254870` kinds 0 and 1).
constexpr std::int32_t kNameFont = 0xF;
constexpr std::int32_t kSlashFont = 0x12;   // the font of the two-player race's lap "/" (`0x2538F0`, `0x2573E0`)

struct HudFont {
  std::int32_t id = 0;                              // the original's font number (the first argument of the text routine)
  std::uint64_t texture = 0;                        // the register of the picture its glyphs are on
  std::int32_t u = 0, v = 0;                        // the grid's corner on that picture, in texels
  std::int32_t cellWidth = 0, cellHeight = 0;       // one glyph's cell
  std::int32_t cellsPerRow = 0;
  std::array<std::uint8_t, kFontCharacters> advance{};   // how far the next glyph starts, by character - 0x20
  std::int32_t sheet = -1;                          // the picture in `HudArt::sheets` (set by the art's builder)
};

// The font `id` (0 to 0x64: the larger numbers are the routine's other branch). Fails, saying why, for a number outside that or a table the image cannot answer or a grid with no cells.
core::Outcome<HudFont> readHudFont(const ExecutableImage& image, const HudRelease& release, std::int32_t id);

}  // namespace kamata::assets
