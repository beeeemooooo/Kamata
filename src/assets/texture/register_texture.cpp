#include "assets/texture/register_texture.h"

#include <algorithm>
#include <array>
#include <string>

#include "assets/texture/indexed_readback.h"
#include "core/contract.h"

namespace kamata::assets {

namespace {

constexpr std::uint32_t kLargestSizeLog2 = 10;
constexpr std::uint32_t kPaletteEntries8 = 256;
constexpr std::uint32_t kPaletteEntries4 = 16;
constexpr std::uint32_t kLargestPaletteOffset4 = 15;  // CSA counts groups of 16 entries inside the 256-entry buffer

}  // namespace

RegisterFields parseTextureRegister(std::uint64_t tex0) {
  RegisterFields fields;
  fields.texelBlock = static_cast<std::uint32_t>(tex0 & 0x3FFF);
  fields.widthIn64 = static_cast<std::uint32_t>((tex0 >> 14) & 63);
  fields.formatCode = static_cast<std::uint32_t>((tex0 >> 20) & 63);
  fields.widthLog2 = static_cast<std::uint32_t>((tex0 >> 26) & 15);
  fields.heightLog2 = static_cast<std::uint32_t>((tex0 >> 30) & 15);
  fields.paletteBlock = static_cast<std::uint32_t>((tex0 >> 37) & 0x3FFF);
  fields.paletteFormat = static_cast<std::uint32_t>((tex0 >> 51) & 15);
  fields.paletteMode = static_cast<std::uint32_t>((tex0 >> 55) & 1);
  fields.paletteOffset = static_cast<std::uint32_t>((tex0 >> 56) & 31);
  return fields;
}

void RegisterRects::include(std::uint64_t texture, std::int64_t u, std::int64_t v, std::int64_t width, std::int64_t height) {
  Extent& e = byRegister_[texture];
  const std::int64_t u0 = std::max<std::int64_t>(u, 0), v0 = std::max<std::int64_t>(v, 0), u1 = u + width, v1 = v + height;
  if (u1 <= u0 || v1 <= v0) return;
  if (!e.any) {
    e = {u0, v0, u1, v1, true};
    return;
  }
  e.u0 = std::min(e.u0, u0);
  e.v0 = std::min(e.v0, v0);
  e.u1 = std::max(e.u1, u1);
  e.v1 = std::max(e.v1, v1);
}

TextureRect RegisterRects::of(std::uint64_t texture) const {
  const auto found = byRegister_.find(texture);
  if (found == byRegister_.end()) core::contractViolation("RegisterRects::of: a register nobody named");
  if (!found->second.any) return {};
  const Extent& e = found->second;
  const auto clamp = [](std::int64_t n) { return static_cast<std::uint32_t>(std::min<std::int64_t>(n, 0x7FFFFFFF)); };
  return {clamp(e.u0), clamp(e.v0), clamp(e.u1 - e.u0), clamp(e.v1 - e.v0)};
}

core::Outcome<CpuTexture> readRegisterTexture(const gs::ImageMemory& memory, const RegisterFields& fields, const std::optional<TextureArea>& area) {
  auto window = readRegisterTextureRect(memory, fields, area, TextureRect{0, 0, ~0u, ~0u});
  if (!window.ok()) return core::Outcome<CpuTexture>::failure(window.error);
  return core::Outcome<CpuTexture>::success(std::move(window.value.texture));
}

core::Outcome<RegisterWindow> readRegisterTextureRect(const gs::ImageMemory& memory, const RegisterFields& fields, const std::optional<TextureArea>& area, const TextureRect& wanted) {
  const auto refuse = [](const std::string& what) { return core::Outcome<RegisterWindow>::failure("texture: " + what); };
  const std::optional<gs::PixelFormat> format = gs::formatFromCode(fields.formatCode);
  if (!format) return refuse("pixel storage mode " + std::to_string(fields.formatCode) + " is not one this layer reads");
  if (fields.widthLog2 > kLargestSizeLog2 || fields.heightLog2 > kLargestSizeLog2) return refuse("a texture larger than 1024 texels");
  if (fields.widthIn64 == 0 || (!gs::usesWordPlaces(*format) && fields.widthIn64 % 2 != 0)) return refuse("a buffer width the format cannot have");

  RegisterWindow window;
  window.fullWidth = 1u << fields.widthLog2;
  window.fullHeight = 1u << fields.heightLog2;
  window.u = std::min(wanted.u, window.fullWidth);
  window.v = std::min(wanted.v, window.fullHeight);
  CpuTexture& texture = window.texture;
  texture.width = std::min(wanted.width, window.fullWidth - window.u);
  texture.height = std::min(wanted.height, window.fullHeight - window.v);
  const gs::PixelBuffer texels{fields.texelBlock, fields.widthIn64, *format};
  const std::size_t count = std::size_t{texture.width} * texture.height;

  // The bottom right pixel is the last of the texture in memory (the last block of the last page), so one test covers every texel.
  const std::uint32_t lastPlace = gs::pixelPlace(texels, window.fullWidth - 1, window.fullHeight - 1);
  const std::uint32_t lastBlock = gs::usesWordPlaces(*format) ? gs::blockOfWord(lastPlace) : gs::blockOfIndexed(*format, lastPlace);
  if (area && (fields.texelBlock < area->firstTexelBlock || lastBlock >= area->endTexelBlock)) return refuse("texels from block " + std::to_string(fields.texelBlock) + " to " + std::to_string(lastBlock) + " are not inside the area the texture may lie in");

  if (*format == gs::PixelFormat::Ct32) {
    texture.colours.resize(count);
    memory.readRect(texels, window.u, window.v, texture.width, texture.height, std::span<std::uint32_t>(texture.colours));
    return core::Outcome<RegisterWindow>::success(std::move(window));
  }

  if (fields.paletteFormat != static_cast<std::uint32_t>(gs::PixelFormat::Ct32)) return refuse("a palette that is not 32-bit colour");
  if (fields.paletteMode != 0) return refuse("a palette in the second layout (CSM2)");
  const bool eightBit = gs::isEightBit(*format);
  if (eightBit && fields.paletteOffset != 0) return refuse("an 8-bit texture with a palette offset");
  if (!eightBit && fields.paletteOffset > kLargestPaletteOffset4) return refuse("a palette offset of " + std::to_string(fields.paletteOffset) + " groups of 16 entries (at most 15)");
  const std::uint32_t entries = eightBit ? kPaletteEntries8 : kPaletteEntries4;
  for (std::uint32_t entry = 0; area && entry < entries; ++entry) {
    const std::uint32_t block = gs::paletteEntryBlock(fields.paletteBlock, fields.paletteOffset * 16 + entry);
    if (fields.paletteBlock < area->endTexelBlock || block >= area->endPaletteBlock) return refuse("palette entry " + std::to_string(entry) + " at block " + std::to_string(block) + " is not inside the palette area the texture may use");
  }
  const std::array<std::uint32_t, 256> read = gs::readPalette(memory, fields.paletteBlock, fields.paletteOffset * 16, entries);
  texture.palette = read;
  texture.indexed = true;
  texture.indices = gs::readIndices(memory, texels, window.u, window.v, texture.width, texture.height);
  return core::Outcome<RegisterWindow>::success(std::move(window));
}

}  // namespace kamata::assets
