#pragma once
// The second half of a car texture: reading the texture a draw's TEX0 names out of the composed cache
// (docs/formats/GS_IMAGE_MEMORY.md, 6): the texels in the mode TEX0 gives, and for an indexed texture its palette.
#include <cstdint>

#include "assets/geometry/texture_key.h"
#include "assets/texture/cpu_texture.h"
#include "assets/texture/gs_image_memory.h"
#include "core/outcome.h"

namespace kamata::assets {

// The texture `tex0` (the 64-bit register value) names, read from `memory`. Only the textures the cache serves: indexed (8 or 4 bits)
// with a 32-bit palette in the first layout, or 32-bit colour, with every texel and palette entry read inside the cache's areas
// (car_cache.h). Anything else fails saying which field is out of range.
core::Outcome<CpuTexture> readCarTexture(const gs::ImageMemory& memory, std::uint64_t tex0);

// The same for the key a car draw's material names its texture by (geometry/texture_key.h): where the texels and the palette are, in the terms of
// the register's fields; the draw's own `TextureKey` and a TEX0 name one texture.
core::Outcome<CpuTexture> readCarTexture(const gs::ImageMemory& memory, const geometry::TextureKey& key);

}  // namespace kamata::assets
