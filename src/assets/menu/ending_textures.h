#pragma once
// The ending's textures (K8, docs/status/k8/ending.md): the pack's two chains, sent as they are by `0x21F980`: section 0x38 (the title cards and the radio ticker, `0x247100`'s) and 0x39 (the staff roll's letters and its
// grid, `0x247690`'s), and the cut of a font's grid out of them. Read from the unpacked entry (`readEndingArt`).
#include <cstdint>
#include <span>
#include <vector>

#include "assets/hud/hud_font.h"
#include "assets/menu/packed_picture.h"
#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::uint32_t kEndingCardSection = 0x38, kEndingRollSection = 0x39;
struct EndingTextures {
  PackedPicture cards, roll;
  std::vector<PackedCellSheet> cardCells;   // the cards' texture's rectangles each on a sheet of its own (the 8-bit pictures and the 4-bit strips overlap on `cards`' one sheet)
};
core::Outcome<EndingTextures> readEndingTexturesFromPack(std::span<const std::uint8_t> pack);

// The grid of `font` (a text routine descriptor) cut from `texture`: the cell whose block and palette are the font's texture word's base and palette, its rows from the font's corner. The staff roll's names
// use fonts 18 and 21 (0x76 and 0x79 in fixed point), whose letters are the roll's texture (section 0x39) [observed: their words name its cells at (0,360) and (0,552)]. Fails when no cell holds the grid.
core::Outcome<RgbaSheet> endingFontSheet(const PackedPicture& texture, const HudFont& font);

}  // namespace kamata::assets
