#pragma once
// A packed picture of the game's picture packs (docs/formats/MENU_INTRO.md): a section expanded by the game's decoder `0x238890` and read as a run of image transfers into one sheet. The New Entry opening's pack
// (assets/menu/menu_intro.h) and the ending's (assets/menu/ending_pictures.h, K8) are made of them. Plain data, read from the user's disc, never stored in the program.
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "assets/sprite_sheet.h"
#include "core/outcome.h"

namespace kamata::assets {

// One rectangle of a picture that carries its own palette (the sprite sheets are cut from several of them): where it lies on the sheet, and the block of its palette (what a draw's texture word names).
struct PackedCell {
  std::uint32_t paletteBlock = 0;
  std::uint32_t x = 0, y = 0, width = 0, height = 0;
  std::uint32_t block = 0;   // the chip's block the rectangle's transfer writes to (what a draw's texture word's base names)
};

struct PackedPicture {
  RgbaSheet sheet;                // every rectangle painted with its own palette; texels no rectangle writes are transparent black
  std::vector<PackedCell> cells;  // in the order of the pack's transfers
};

// A rectangle of a picture with its own pixels (a sheet of its own, its palette applied): the rectangles of different blocks may overlap on the picture's one sheet, where the later paints over the earlier.
struct PackedCellSheet {
  PackedCell cell;
  RgbaSheet sheet;
};

// `0x238890(source, dest)`: the packed stream of a picture (a distance-bits byte, a first flag byte, then groups of seven items with a flag byte each; a flag bit set is one literal, clear a two-byte match whose big-endian word
// is the length above the distance bits and the distance below them) expanded until a flag byte of 0 [observed @ 0x238890]. Fails for a stream that ends inside a group or a match, a match that reaches before the output,
// or an output past `limit` bytes.
core::Outcome<std::vector<std::uint8_t>> expandPackedStream(std::span<const std::uint8_t> packed, std::size_t limit);

// One section expanded and read as a run of image transfers. `subject` names the picture in a refusal.
core::Outcome<PackedPicture> readPackedPicture(std::span<const std::uint8_t> section, const std::string& subject);

// A section that is the chain itself, not packed (the ending's textures, sent as they are by `0x21F980`): read the same way, without the expansion.
core::Outcome<PackedPicture> readChainPicture(std::span<const std::uint8_t> chain, const std::string& subject);

// The same chain's rectangles, each as a sheet of its own, in the order of the transfers (what a draw's texture word selects: its block and palette).
core::Outcome<std::vector<PackedCellSheet>> readChainCells(std::span<const std::uint8_t> chain, const std::string& subject);

}  // namespace kamata::assets
