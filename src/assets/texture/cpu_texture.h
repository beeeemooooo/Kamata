#pragma once
// A decoded texture on the CPU, with no graphics API in it: either indexed (one index per texel and a palette of 256 colours) or
// plain colour (one 32-bit word per texel). The loader makes them, the renderer uploads them; nothing here knows about either.
#include <array>
#include <cstdint>
#include <vector>

namespace kamata::assets {

// Colours are 32-bit words with red in the low byte, then green, blue and alpha, as the game stores them (alpha 0x80 is opaque).
inline constexpr std::uint32_t kGameOpaqueAlpha = 0x80;
struct CpuTexture {
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  bool indexed = false;
  std::vector<std::uint8_t> indices;             // width * height, row after row, when indexed
  std::array<std::uint32_t, 256> palette{};      // when indexed; entries past the mode's colour count are zero
  std::vector<std::uint32_t> colours;            // width * height, row after row, when not indexed
};

// A game colour word as 8-bit RGBA (the same layout, alpha scaled so that 0x80 is 255 and above clamps; the colour channels are as they are): the one rule every texture the
// renderer receives goes through.
std::uint32_t expandGameColour(std::uint32_t word);

// Whether a texel of `texture` expands to an alpha below 255 (its game alpha below 0x80), read from the indices and the palette of an indexed texture (the palette entries its texels use) without
// expanding it: what the renderer's translucency of the expansion is (`render::isTranslucent`), for a texture expanded only in part (docs/status/k8/memory.md P1).
bool hasTranslucentTexel(const CpuTexture& texture);

// The texture as one colour word per texel, whichever kind it is.
std::vector<std::uint32_t> toColours(const CpuTexture& texture);

// The texture as RGBA8 bytes (red, green, blue, alpha per texel, rows after rows), every colour through `expandGameColour`: what a pass uploads.
std::vector<std::uint8_t> toRgba8(const CpuTexture& texture);

}  // namespace kamata::assets
