#pragma once
// Two small tables of the menus' executable that Kamata's own settings menu draws with (docs/status/settings/s0.md): the information line's character-to-glyph table and glyph advances (the game's `0x2508A8`: the table at
// 0x32B1E8, the advances at 0x307330), and the button-hint strip's sprite ids (0x316B00, row 0: up, down, left, right, Back, OK, ..., the dot). Plain numbers, read from the user's executable at run time.
#include <array>
#include <cstdint>
#include <vector>

#include "assets/executable_image.h"
#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::uint32_t kInfoGlyphCharacters = 0x60;   // the characters 0x20 to 0x7F

struct InfoGlyphTables {
  std::array<std::uint16_t, kInfoGlyphCharacters> glyph{};   // a glyph index by character - 0x20
  std::vector<std::uint16_t> advance;                         // each glyph's advance, up to the highest glyph index the table names (at most 0x200)
};

core::Outcome<InfoGlyphTables> readInfoGlyphTables(const ExecutableImage& image);

// The nine sprite ids of the hint strip's first row.
core::Outcome<std::array<std::uint32_t, 9>> readHintSprites(const ExecutableImage& image);

}  // namespace kamata::assets
