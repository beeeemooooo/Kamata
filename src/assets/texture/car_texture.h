#pragma once
// The cars' textures, many at a time (docs/formats/GS_IMAGE_MEMORY.md, 6): for each car's context, compose its chains once
// (car_cache.h) and read every TEX0 it is drawn with (car_texture_readback.h), on as many threads as given.
#include <cstdint>
#include <span>
#include <vector>

#include "assets/texture/cpu_texture.h"
#include "core/outcome.h"
#include "core/status.h"

namespace kamata::assets {

// One car's texture context: its chains in call order, and the TEX0 values it is drawn with. The spans do not own the bytes: the
// caller keeps them alive until buildCarTextures returns.
struct CarTextureContext {
  std::vector<std::span<const std::uint8_t>> chains;
  std::vector<std::uint64_t> tex0s;
};

// What came out of one context: the composition's status, and one outcome per TEX0 in the order given (all failed with the same
// message when the composition failed).
struct CarTextureSet {
  core::Status composition;
  std::vector<core::Outcome<CpuTexture>> textures;
};

// Builds every context's textures on `threads` threads. The contexts are cut into fixed contiguous blocks of about equal work and
// each result goes to its own slot, so the output is the same for any thread count.
std::vector<CarTextureSet> buildCarTextures(std::span<const CarTextureContext> contexts, unsigned threads);

}  // namespace kamata::assets
