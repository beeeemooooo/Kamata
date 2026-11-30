#pragma once
// The pictures of the smoke (docs/formats/SMOKE.md): each particle is drawn from three 32 x 32 pictures, the mask whose alpha the first sprite writes into the picture's alpha and the two
// tint layers the other two sprites add through that alpha. They are one archive entry, a chain of image transfers (the 32 x 128 atlas in two halves and the two palettes), which
// the race sends to the chip's memory before the particles are drawn; the sprites read it by texture register at the rows the game's region clamps name. Played here into a memory of its own and
// read back, as the cars' reflection pictures are.
#include <cstdint>
#include <span>

#include "assets/game_files.h"
#include "assets/release.h"
#include "assets/texture/cpu_texture.h"
#include "core/outcome.h"

namespace kamata::assets {

constexpr std::uint32_t kSmokePictureSize = 32;   // every picture is 32 x 32 texels

// The three pictures as they are stored (indexed, with their palettes; the layers share one palette, the mask has its own).
struct SmokePictures {
  CpuTexture mask;        // rows 32 to 63 of the mask register's texture: the sprite A
  CpuTexture layerOne;    // rows 64 to 95 of the layer register's texture: the sprite B1
  CpuTexture layerTwo;    // rows 96 to 127: the sprite B2
};

// Plays the entry's chain and reads the three pictures the release's registers name. Fails, saying what, for a file that is not a bundle of one chain, a chain that is more than plain
// transfers, or a texture of another size.
core::Outcome<SmokePictures> readSmokePictures(std::span<const std::uint8_t> entry, const SmokeRelease& release);

// The whole path: the entry read from the archive and played.
core::Outcome<SmokePictures> loadSmokePictures(GameFiles& game);

}  // namespace kamata::assets
