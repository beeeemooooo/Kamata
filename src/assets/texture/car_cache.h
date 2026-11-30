#pragma once
// The car texture cache (docs/formats/GS_IMAGE_MEMORY.md, 6). The game keeps one shared 8-bit texture cache in the chip's memory at
// block 0x1A80, with the palettes after it from block 0x1E80, and before every car's draws it plays the car's chains into it:
// uploads of texels and palettes, race-number glyphs and flat fills. A car's texture is a function of the chains it played, in
// order, and of the TEX0 of its draw; this is the first half of that function, the composition.
#include <cstdint>
#include <span>

#include "assets/texture/gs_image_memory.h"
#include "core/status.h"

namespace kamata::assets {

// The cache, in blocks of 256 bytes: texels in [kCarCacheFirstBlock, kCarCacheEndBlock), palettes in [kCarCacheEndBlock, kCarPaletteEndBlock).
constexpr std::uint32_t kCarCacheFirstBlock = 0x1A80;
constexpr std::uint32_t kCarCacheEndBlock = 0x1E80;
constexpr std::uint32_t kCarPaletteEndBlock = 0x1F00;

// Plays `chains`, in the order the car called them, on `memory` (a zero memory for a fresh context). Fails, naming the chain's
// position in the context, on the first chain that is not plain transfers and flat fills.
core::Status composeChains(std::span<const std::span<const std::uint8_t>> chains, gs::ImageMemory& memory);

}  // namespace kamata::assets
