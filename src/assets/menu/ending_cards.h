#pragma once
// The ending's title cards, the radio ticker and the lit grid (K8, docs/status/k8/ending.md 5b): what the staff roll's `0x247100` draws behind the names. Their data is the game's own: the table of the cards' records
// (`0x304218`, 16 records of 0x28 bytes: the 15 cards and the second card's letters), the first card's two sprite records, the pack's texture 0x38 (cut here into the cells the draws' texture words name, one sheet
// each) and, drawn from the game's code, the 16 by 16 grid tile `0x246340` draws into the chip's memory (a sheet of 16 by 12 of them for the layer, which has no repeating textures). Plain data from the user's disc.
#include <array>
#include <cstdint>
#include <vector>

#include "assets/executable_image.h"
#include "assets/menu/packed_picture.h"
#include "assets/release.h"
#include "assets/sprite_sheet.h"
#include "core/outcome.h"

namespace kamata::assets {

// A card's record (`0x246A58`'s): the picture's texture word and the two corners of the texels it reads (the chip's UV words, sixteenths), and the rectangle of its sprite as the game keeps it, in sixteenths of the
// screen's pixel: the centre (x, y) and the half size (width, height) it starts with, and what each gains over the card's length.
struct EndingCardRecord {
  std::uint64_t texture = 0;
  std::uint32_t uvFirst = 0, uvSecond = 0;
  std::int16_t x = 0, y = 0, width = 0, height = 0;
  std::int16_t dx = 0, dy = 0, dwidth = 0, dheight = 0;
};

// One sprite of the first card (`0x2460D0`, the record `0x24B248` and `0x24B440` read): texture word, the texel corners, the texel rectangle's size in sixteenths and its pivot (where it is placed from).
struct EndingStrip {
  std::uint64_t texture = 0;
  std::uint32_t uvFirst = 0, uvSecond = 0;
  std::int32_t width = 0, height = 0, pivotX = 0, pivotY = 0;
};

// One piece of the second card's crew line (`0x246660`): texel corners, where it starts, what it drifts over the card, and its size, all in sixteenths.
struct EndingCrewPiece {
  std::uint32_t uvFirst = 0, uvSecond = 0;
  std::int16_t x = 0, y = 0, dx = 0, dy = 0, width = 0, height = 0;
};

inline constexpr std::size_t kEndingCardRecords = 16, kEndingStrips = 2, kEndingCrewPieces = 3;
struct EndingCardTables {
  std::array<EndingCardRecord, kEndingCardRecords> records;   // the table at EndingRelease::cardTable: 15 cards, then the second card's letters
  std::array<EndingStrip, kEndingStrips> strips;              // the first card's logo and its line of text
  std::array<EndingCrewPiece, kEndingCrewPieces> crew;        // the second card's three pieces
  std::uint64_t crewTexture = 0, tickerTexture = 0;           // the texture words of the crew line and of the radio ticker (EndingRelease)
};

core::Outcome<EndingCardTables> readEndingCardTables(const ExecutableImage& image, const EndingRelease& release);

// The lit grid's tile (`0x246340`: a 16 by 16 square, alpha 0xC0, with lines of alpha 0x60 on every fourth row and column, colour 0) laid 16 by 12 times, as the factor of Blend2d::Scale (alpha 0.5 is a factor of
// 1: the chip's alpha byte over 256, so 0xC0 is 1.5 and 0x60 is 0.75).
inline constexpr std::uint32_t kEndingGlowTile = 16, kEndingGlowTilesWide = 16, kEndingGlowTilesHigh = 12;
RgbaSheet endingGlowSheet();

}  // namespace kamata::assets
