#pragma once
// What the dot lattice (render/menu/menu_lattice.h) takes from the user's disc and executable: the oval picture its cells are textured with, and the constants of the code. The texture register is built by six
// instructions of `0x275AA8` (read from the executable); the picture is the region of that texture the cells use, from the menus' picture upload that holds it (docs/formats/MENU_ART.md 9).
#include <cstdint>

#include "assets/executable_image.h"
#include "assets/game_files.h"
#include "assets/sprite_sheet.h"
#include "core/outcome.h"

namespace kamata::assets {

struct LatticeArt {
  RgbaSheet oval;                 // the cells' texture: its first 128 by 154 texels (the cells use s from 0 to 0.5 and t from 0 to the step) with the palette the register names
  float textureStep = 0;          // the texture's second coordinate step (the executable's 0.6)
  std::uint64_t textureRegister = 0;   // the register as the code builds it
};

// The texture register the code builds from its six instructions at `MenuRelease::latticeTextureCode`. Fails when they are not the expected ones.
core::Outcome<std::uint64_t> readLatticeTextureRegister(const ExecutableImage& image, const MenuRelease& release);

// Reads the register, the constants and the picture (plays the picture upload that writes the register's block). Fails, saying why, when the register's block is written by none of the menus' pictures.
core::Outcome<LatticeArt> readLatticeArt(GameFiles& game, const ExecutableImage& image);

}  // namespace kamata::assets
