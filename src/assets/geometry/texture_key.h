#pragma once
// How a draw names its texture: where the texels and the palette are in the texture memory the game fills from a course's or a car's
// texture chain (docs/formats). The texture lift decodes the chains into textures under the same names, so a draw finds its texture by
// this key. Kept apart from the material so that the texture code reads this and nothing else of the geometry.
#include <compare>
#include <cstdint>

namespace kamata::assets::geometry {

enum class TexelFormat : std::uint8_t {
  Rgba32,
  Rgb24,
  Rgba16,
  Rgba16Alternate,
  Indexed8,
  Indexed4,
  Indexed8High,
  Indexed4HighLow,
  Indexed4HighHigh,
};

enum class PaletteFormat : std::uint8_t { Rgba32, Rgba16, Rgba16Alternate };

// How the game names a texture: where its texels and palette sit in the texture memory the game fills from the course's or the
// car's texture chain (docs/formats). The texture lift decodes the chains into textures under the same names, so a draw finds its
// texture by this key.
struct TextureKey {
  std::uint16_t base = 0;          // the texels' block address, in 64-word blocks
  std::uint8_t bufferWidth = 0;    // the buffer width, in 64-texel units
  TexelFormat format = TexelFormat::Rgba32;
  std::uint8_t widthLog2 = 0;
  std::uint8_t heightLog2 = 0;
  std::uint16_t paletteBase = 0;   // an indexed texture's palette, in 64-word blocks
  PaletteFormat paletteFormat = PaletteFormat::Rgba32;
  bool paletteLinear = false;      // the palette is stored in the linear layout, not the swizzled one
  std::uint8_t paletteOffset = 0;  // the first palette entry, in 16-entry steps

  auto operator<=>(const TextureKey&) const = default;
};

}  // namespace kamata::assets::geometry
