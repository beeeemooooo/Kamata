#include "assets/texture/car_texture_readback.h"

#include <string>

#include "assets/texture/car_cache.h"
#include "assets/texture/register_texture.h"

namespace kamata::assets {

namespace {

const TextureArea kCarArea{kCarCacheFirstBlock, kCarCacheEndBlock, kCarPaletteEndBlock};

core::Outcome<CpuTexture> failure(const std::string& what) { return core::Outcome<CpuTexture>::failure("car texture: " + what); }

}  // namespace

core::Outcome<CpuTexture> readCarTexture(const gs::ImageMemory& memory, std::uint64_t tex0) { return readRegisterTexture(memory, parseTextureRegister(tex0), kCarArea); }

core::Outcome<CpuTexture> readCarTexture(const gs::ImageMemory& memory, const geometry::TextureKey& key) {
  RegisterFields fields{};
  switch (key.format) {
    case geometry::TexelFormat::Rgba32: fields.formatCode = static_cast<std::uint32_t>(gs::PixelFormat::Ct32); break;
    case geometry::TexelFormat::Indexed8: fields.formatCode = static_cast<std::uint32_t>(gs::PixelFormat::T8); break;
    case geometry::TexelFormat::Indexed4: fields.formatCode = static_cast<std::uint32_t>(gs::PixelFormat::T4); break;
    default: return failure("a texel format the cache does not serve");
  }
  if (key.paletteFormat != geometry::PaletteFormat::Rgba32) return failure("a palette that is not 32-bit colour");
  fields.texelBlock = key.base;
  fields.widthIn64 = key.bufferWidth;
  fields.widthLog2 = key.widthLog2;
  fields.heightLog2 = key.heightLog2;
  fields.paletteBlock = key.paletteBase;
  fields.paletteFormat = static_cast<std::uint32_t>(gs::PixelFormat::Ct32);
  fields.paletteMode = key.paletteLinear ? 1 : 0;
  fields.paletteOffset = key.paletteOffset;
  return readRegisterTexture(memory, fields, kCarArea);
}

}  // namespace kamata::assets
