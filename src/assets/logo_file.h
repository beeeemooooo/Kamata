#pragma once
// The Namco logo's file (docs/formats/LOGO.md): R5.ALL's logo entry, which the game's attract loop loads once for the picture it shows before the title. A pack of two sections:
//   0, a table of points: the "namco" wordmark as 2,729 dots, each with a red intensity and a place;
//   1, a model in the car file's form (a part set of five parts, 82 strips: the same wordmark as a thin plate) and four chains of image transfers, the pictures the logo's draws use.
// This header says what the file holds as plain values; how the logo moves, fades and is drawn is the logo screen's and the renderer's. No offset of the file is kept.
#include <cstdint>
#include <span>
#include <vector>

#include "assets/game_files.h"
#include "assets/geometry/car_part.h"
#include "assets/texture/cpu_texture.h"
#include "core/outcome.h"

namespace kamata::assets {

// The six groups the loader sorts the points into by their place across the screen; the logo's build-up times each group on its own (docs/formats/LOGO.md 2).
inline constexpr std::uint32_t kLogoPointGroups = 6;

// The chain of the glass sphere picture the model's environment pass reads (docs/formats/LOGO.md 3).
inline constexpr std::uint32_t kLogoSphereChain = 1;

// The sixteenths of a field line the game adds to every dot's y (0x68) when it makes the dot's draw record (`0x2B78D0`): the wordmark's place on the screen is the file's place plus this.
inline constexpr std::int32_t kLogoPointDrop = 0x68;

// One dot of the wordmark. The place is in sixteenths of a pixel of the 640-wide picture counted from its top left corner (the file stores the chip's own coordinates, which carry the
// screen's offset; it is taken off here), and `y` counts lines of one field: the picture is 224 lines high and each line of it is two of the 448 the frame has.
struct LogoPoint {
  std::uint8_t intensity = 0;  // the red of the dot, 1 to 255 (the dot is (intensity, 0, 0); the disc's are 1 to 216)
  std::int32_t x = 0;
  std::int32_t y = 0;
  std::uint8_t group = 0;      // 0 to 5 by x
};

// One picture of one of the file's four chains: a rectangle of an image the chain sends to the chip's memory, read with the palette the chain sends after it. The chains are a 4-bit patch
// the model's strips sample (0), a 256 x 256 sphere (1), a 512 x 512 streak (2) and a 4-bit atlas of the letters and "PRODUCED BY" (3, in 11 pieces that each have a palette of their own).
struct LogoImage {
  std::uint32_t chain = 0;         // 0 to 3, the order of the chains in the file
  std::uint32_t x = 0, y = 0;      // the rectangle's place in its image (the atlas's pieces tile one)
  CpuTexture texture;              // indexed: indices, palette of 16 or 256 entries
};

struct LogoFile {
  std::vector<LogoPoint> points;         // in the file's order
  std::vector<geometry::CarPart> parts;  // the model's parts, in the order of the part set; every draw of it samples images[0] (checked)
  std::vector<LogoImage> images;         // in the file's order: chain 0, 1, 2, then the atlas's 11 pieces
};

// Reads the logo entry's unpacked bytes. Fails, saying what is wrong, for a pack that is not two sections, a point table whose count the section cannot hold or that has no end record, a
// dot with a colour other than red, a model that does not lift, a chain that is not a plain run of transfers, a transfer that is not followed by its palette of the right size, and a model whose draws name
// a texture the first chain does not send.
core::Outcome<LogoFile> parseLogoFile(std::span<const std::uint8_t> entry);

// The whole path: the release's logo entry read from the archive and parsed.
core::Outcome<LogoFile> loadLogoFile(GameFiles& game);

}  // namespace kamata::assets
