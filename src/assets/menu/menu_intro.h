#pragma once
// The pictures of the opening of New Entry (screen 0x11, docs/formats/MENU_INTRO.md): the archive entry `IntroRelease::pictureEntry` is a pack of 13 pictures, each a chain of packets that the game sends to the
// graphics chip (`0x23F090` state 4 decodes picture n with `0x238890` into its table, `0x21FD98` sends it). Read at load and converted: a picture is the rectangles its transfers carry, so no model of the chip's
// memory is needed. Plain data, read from the user's disc, never stored in the program.
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "assets/game_files.h"
#include "assets/menu/packed_picture.h"
#include "assets/sprite_sheet.h"
#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::uint32_t kIntroPictureCount = 13;

struct IntroPictures {
  std::array<PackedPicture, kIntroPictureCount> pictures;
};

// The 13 pictures of the pack `pack` (the unpacked entry): section n expanded and read as a run of image transfers. Fails, naming the picture, for anything the readers refuse.
core::Outcome<IntroPictures> readIntroPicturesFromPack(std::span<const std::uint8_t> pack);

// The pack of the opening's pictures from the disc, then `readIntroPicturesFromPack`.
core::Outcome<IntroPictures> readIntroPictures(GameFiles& game);

}  // namespace kamata::assets
