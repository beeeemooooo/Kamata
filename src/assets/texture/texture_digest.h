#pragma once
// The identity of a decoded texture: the two hashes the stored table of the K2 oracle holds for every (context, TEX0) pair
// (docs/research/k2-oracle-dumps.md, 4; docs/formats/GS_IMAGE_MEMORY.md, 7). A texture's digest depends on its texels and palette
// alone, so it is the same whichever thread decoded it.
#include <cstdint>
#include <string>

#include "assets/texture/cpu_texture.h"

namespace kamata::assets {

struct TextureDigest {
  // FNV-1a 64 of the texels: the indices, one byte each, or the colours as four little-endian bytes each.
  std::uint64_t texelHash = 0;
  // SHA-256 of the same bytes followed, for an indexed texture, by its palette as 256 little-endian words (1,024 bytes).
  std::string fullHash;  // 64 lowercase hex digits
};

TextureDigest digestTexture(const CpuTexture& texture);

}  // namespace kamata::assets
