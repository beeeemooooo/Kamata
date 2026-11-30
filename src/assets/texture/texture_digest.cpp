#include "assets/texture/texture_digest.h"

#include <vector>

#include "core/hash.h"
#include "core/sha256.h"

namespace kamata::assets {

namespace {

std::vector<std::uint8_t> littleEndianBytes(const std::uint32_t* words, std::size_t count) {
  std::vector<std::uint8_t> bytes(count * 4);
  for (std::size_t i = 0; i < count; ++i) {
    for (std::size_t b = 0; b < 4; ++b) bytes[4 * i + b] = static_cast<std::uint8_t>(words[i] >> (8 * b));
  }
  return bytes;
}

}  // namespace

TextureDigest digestTexture(const CpuTexture& texture) {
  const std::vector<std::uint8_t> texels = texture.indexed ? texture.indices : littleEndianBytes(texture.colours.data(), texture.colours.size());
  TextureDigest digest;
  digest.texelHash = core::fnv1a64(texels.data(), texels.size());
  core::Sha256 sha;
  sha.update(texels);
  if (texture.indexed) sha.update(littleEndianBytes(texture.palette.data(), texture.palette.size()));
  digest.fullHash = core::toHex(sha.finish());
  return digest;
}

}  // namespace kamata::assets
