#include "render/texture_codec/texture_codec.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <mutex>
#include <stdexcept>

#include "bc7decomp.h"
#include "bc7enc.h"

namespace kamata::render {
namespace {

// bc7enc's tables, made once before the first block (its own rule).
void initEncoder() {
  static std::once_flag once;
  std::call_once(once, [] { bc7enc_compress_block_init(); });
}

// The block at (bx, by) of `level` as bc7enc's R, G, B, A bytes, its alphas set to 255; a block past the level's edge (a level of 1 or 2 texels) repeats the edge's texels.
void readBlock(const SceneTextureLevel& level, std::uint32_t bx, std::uint32_t by, std::uint8_t (&rgba)[64]) {
  for (std::uint32_t y = 0; y < 4; ++y)
    for (std::uint32_t x = 0; x < 4; ++x) {
      const std::uint32_t texel = level.texels[std::size_t{std::min(by + y, level.height - 1)} * level.width + std::min(bx + x, level.width - 1)];
      std::uint8_t* out = &rgba[(y * 4 + x) * 4];
      out[0] = static_cast<std::uint8_t>(texel);
      out[1] = static_cast<std::uint8_t>(texel >> 8);
      out[2] = static_cast<std::uint8_t>(texel >> 16);
      out[3] = 0xFF;
    }
}

// The levels of `texture` halve from a first level whose sides are multiples of 4, each holding what `storage` needs.
bool halvingChain(const SceneTexture& texture) {
  if (texture.levels.empty()) return false;
  const SceneTextureLevel& first = texture.levels[0];
  if (first.width == 0 || first.height == 0 || first.width % 4 != 0 || first.height % 4 != 0) return false;
  std::uint32_t width = first.width, height = first.height;   // halved a level at a time (a shift by the level's number is undefined past 31)
  for (const SceneTextureLevel& level : texture.levels) {
    if (level.width != width || level.height != height || !holdsLevel(texture.storage, level)) return false;
    width = std::max(1u, width / 2);
    height = std::max(1u, height / 2);
  }
  return true;
}

}  // namespace

bool compressible(const SceneTexture& texture) { return texture.storage == TextureStorage::Rgba8 && halvingChain(texture); }

bool wellFormed(const SceneTexture& texture) { return texture.storage == TextureStorage::Bc7 && halvingChain(texture); }

bool blocksOpaque(std::span<const std::uint8_t> blocks) {
  if (blocks.size() % 16 != 0) return false;
  for (std::size_t at = 0; at < blocks.size(); at += 16) {
    bc7decomp::color_rgba texels[16];
    if (!bc7decomp::unpack_bc7(blocks.data() + at, texels)) return false;
    for (const bc7decomp::color_rgba& c : texels) {
      if (c.m_comps[3] != 255) return false;
    }
  }
  return true;
}

SceneTexture compressTexture(const SceneTexture& texture, const TextureCodecOptions& options) {
  if (!compressible(texture)) throw std::invalid_argument("compressTexture: the texture cannot be compressed (render::compressible)");
  initEncoder();
  bc7enc_compress_block_params params;
  bc7enc_compress_block_params_init(&params);
  bc7enc_compress_block_params_init_linear_weights(&params);   // the error in RGB: the colours are the game's, not a photograph's
  params.m_uber_level = std::min(options.quality, static_cast<unsigned>(BC7ENC_MAX_UBER_LEVEL));
  // Mode 6 shares its parity bit between the colour and the alpha, so an opaque block in it can decode to an alpha of 254. Such a block is made again in mode 1 alone, which has no alpha
  // (it decodes to 255): the draw multiplies the blocks' alpha by the plane's, so it must be exactly 1.
  bc7enc_compress_block_params opaqueOnly = params;
  opaqueOnly.m_mode_mask = 1u << 1;
  const auto opaque = [](const std::uint8_t* block) {
    bc7decomp::color_rgba texels[16];
    bc7decomp::unpack_bc7(block, texels);
    return std::all_of(std::begin(texels), std::end(texels), [](const bc7decomp::color_rgba& c) { return c.m_comps[3] == 255; });
  };

  SceneTexture out;
  out.crop = texture.crop;
  out.storage = TextureStorage::Bc7;
  std::uint8_t rgba[64];
  for (const SceneTextureLevel& level : texture.levels) {
    SceneTextureLevel& e = out.levels.emplace_back();
    e.width = level.width;
    e.height = level.height;
    const std::uint32_t blocksWide = (level.width + 3) / 4, blocksHigh = (level.height + 3) / 4;
    e.blocks.resize(std::size_t{blocksWide} * blocksHigh * 16);
    for (std::uint32_t by = 0; by < blocksHigh; ++by)
      for (std::uint32_t bx = 0; bx < blocksWide; ++bx) {
        readBlock(level, bx * 4, by * 4, rgba);
        // (Its result says whether the alpha path was taken, not whether it failed: it cannot fail. Every alpha here is 255, so it is the colour path.)
        std::uint8_t* const block = &e.blocks[(std::size_t{by} * blocksWide + bx) * 16];
        bc7enc_compress_block(block, rgba, &params);
        if (!opaque(block)) {
          bc7enc_compress_block(block, rgba, &opaqueOnly);
          if (!opaque(block)) throw std::logic_error("compressTexture: a block in mode 1 decodes to an alpha that is not 255");
        }
      }
    e.alpha.resize(level.texels.size());
    std::transform(level.texels.begin(), level.texels.end(), e.alpha.begin(), [](std::uint32_t texel) { return static_cast<std::uint8_t>(texel >> 24); });
  }
  return out;
}

SceneTexture compressedFrom(const SceneTexture& texture, std::vector<std::vector<std::uint8_t>> colour) {
  if (!compressible(texture)) throw std::invalid_argument("compressedFrom: the texture cannot be compressed (render::compressible)");
  if (colour.size() != texture.levels.size()) throw std::invalid_argument("compressedFrom: not one run of blocks a level");
  SceneTexture out;
  out.crop = texture.crop;
  out.storage = TextureStorage::Bc7;
  for (std::size_t i = 0; i < texture.levels.size(); ++i) {
    const SceneTextureLevel& level = texture.levels[i];
    if (colour[i].size() != std::size_t{(level.width + 3) / 4} * ((level.height + 3) / 4) * 16) throw std::invalid_argument("compressedFrom: a level's blocks are not its size");
    SceneTextureLevel& e = out.levels.emplace_back();
    e.width = level.width;
    e.height = level.height;
    e.blocks = std::move(colour[i]);
    e.alpha.resize(level.texels.size());
    std::transform(level.texels.begin(), level.texels.end(), e.alpha.begin(), [](std::uint32_t texel) { return static_cast<std::uint8_t>(texel >> 24); });
  }
  return out;
}

SceneTexture decompressTexture(const SceneTexture& texture) {
  if (!wellFormed(texture)) throw std::invalid_argument("decompressTexture: not a well-formed compressed texture (render::wellFormed)");
  SceneTexture out;
  out.crop = texture.crop;
  bc7decomp::color_rgba block[16];
  for (const SceneTextureLevel& e : texture.levels) {
    SceneTextureLevel& level = out.levels.emplace_back();
    level.width = e.width;
    level.height = e.height;
    level.texels.resize(std::size_t{e.width} * e.height);
    const std::uint32_t blocksWide = (e.width + 3) / 4;
    for (std::uint32_t by = 0; by * 4 < e.height; ++by)
      for (std::uint32_t bx = 0; bx * 4 < e.width; ++bx) {
        bc7decomp::unpack_bc7(&e.blocks[(std::size_t{by} * blocksWide + bx) * 16], block);
        for (std::uint32_t y = 0; y < 4 && by * 4 + y < e.height; ++y)
          for (std::uint32_t x = 0; x < 4 && bx * 4 + x < e.width; ++x) {
            const std::size_t i = std::size_t{by * 4 + y} * e.width + bx * 4 + x;
            const bc7decomp::color_rgba& c = block[y * 4 + x];
            // The draw multiplies the blocks' alpha by the plane's: it must be exactly 1 (255), or the plane would not be the alpha drawn.
            if (c.m_comps[3] != 255) throw std::logic_error("decompressTexture: a block decodes to an alpha that is not 255");
            level.texels[i] = std::uint32_t{c.m_comps[0]} | std::uint32_t{c.m_comps[1]} << 8 | std::uint32_t{c.m_comps[2]} << 16 | std::uint32_t{e.alpha[i]} << 24;
          }
      }
  }
  return out;
}

std::uint64_t textureBytes(const SceneTexture& texture) {
  std::uint64_t bytes = 0;
  for (const SceneTextureLevel& level : texture.levels) bytes += level.texels.size() * 4 + level.blocks.size() + level.alpha.size();
  return bytes;
}

}  // namespace kamata::render
