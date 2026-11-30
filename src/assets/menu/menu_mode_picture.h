#pragma once
// The mode pictures of the carousel and the race mode list (docs/formats/MENU_ART.md 10): `0x274428(item, frame)` expands two run-length streams into the screen's texture buffer: 640 by 160 palette
// indices, then 256 palette words. The streams are the pack the menus' loader keeps (`MenuRelease::fontMeshEntry`, `0x24C838` state 0xC): a group of 60 pointers per item (one per animation frame), each
// into the section of its item. Plain data, read from the user's disc, never stored in the program.
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "assets/game_files.h"
#include "assets/sprite_sheet.h"
#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::uint32_t kModePictureWidth = 640, kModePictureHeight = 160;
inline constexpr std::uint32_t kModePictureItems = 14;    // the groups the loader fills (items 0 to 13)
inline constexpr std::uint32_t kModePictureFrames = 60;   // the pointers of a group (the screens ask for `counter / 2`, the counter stops at 0x77)
inline constexpr std::uint32_t kModePicturePaletteWords = 256;

struct ModePicture {
  std::vector<std::uint8_t> indices;                       // kModePictureWidth * kModePictureHeight, row by row
  std::array<std::uint32_t, kModePicturePaletteWords> palette{};   // the game's words: red, green, blue, alpha as bytes, 0x80 is full strength
};

// The pack the pictures are in (the entry `MenuRelease::fontMeshEntry` names), unpacked; kept by the caller for `decodeModePicture`.
core::Outcome<std::vector<std::uint8_t>> readModePicturePack(GameFiles& game);

// Decodes the picture of `item` at `frame` from `pack` (the entry's bytes). Fails, saying what is wrong, for an item or frame out of range, a pointer outside its section or a stream that ends early.
core::Outcome<ModePicture> decodeModePicture(std::span<const std::uint8_t> pack, std::uint32_t item, std::uint32_t frame);

// The picture as RGBA8 (the palette through the game's colour expansion, alpha 0x80 opaque). `swapRedGreen` is `0x274528`, which the race mode list's exit row runs after the decode: it exchanges the first two
// bytes of each palette word [observed @ 0x274528].
RgbaSheet modePictureSheet(const ModePicture& picture, bool swapRedGreen);

}  // namespace kamata::assets
