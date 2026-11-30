#include "assets/texture/indexed_readback.h"

#include "core/contract.h"

namespace kamata::assets::gs {
namespace {

constexpr std::uint32_t kWordsPerBlock = 64;
constexpr std::uint32_t kPaletteBufferWidth = 1;  // a palette is a buffer one unit wide: 16 x 16 pixels fit in it

}  // namespace

std::uint32_t paletteSlot(std::uint32_t entry) { return (entry & 0xE7u) | ((entry & 8u) << 1) | ((entry & 16u) >> 1); }

std::uint32_t blockOfWord(std::uint32_t wordPlace) { return wordPlace / kWordsPerBlock; }

std::uint32_t blockOfIndexed(PixelFormat format, std::uint32_t place) { return format == PixelFormat::T8 ? place / kBlockBytes : place / (kBlockBytes * 2); }

std::uint32_t paletteEntryBlock(std::uint32_t paletteBlock, std::uint32_t entry) {
  const std::uint32_t slot = paletteSlot(entry);
  return blockOfWord(pixelPlace(PixelBuffer{paletteBlock, kPaletteBufferWidth, PixelFormat::Ct32}, slot & 15, slot >> 4));
}

std::array<std::uint32_t, 256> readPalette(const ImageMemory& memory, std::uint32_t paletteBlock, std::uint32_t firstEntry, std::uint32_t count) {
  const PixelBuffer palette{paletteBlock, kPaletteBufferWidth, PixelFormat::Ct32};
  std::array<std::uint32_t, 256> entries{};
  if (firstEntry + count > entries.size()) core::contractViolation("readPalette: the entries run past the palette's 256");
  // The slots of entries 0 to 255 are the 256 pixels of the palette's 16 x 16 block; one read of the block serves them all.
  std::array<std::uint32_t, 256> block;
  memory.readRect(palette, 0, 0, 16, 16, std::span<std::uint32_t>(block));
  for (std::uint32_t entry = 0; entry < count; ++entry) entries[entry] = block[paletteSlot(firstEntry + entry)];
  return entries;
}

std::vector<std::uint8_t> readIndices(const ImageMemory& memory, const PixelBuffer& texels, std::uint32_t width, std::uint32_t height) { return readIndices(memory, texels, 0, 0, width, height); }

std::vector<std::uint8_t> readIndices(const ImageMemory& memory, const PixelBuffer& texels, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height) {
  std::vector<std::uint8_t> indices(std::size_t{width} * height);
  memory.readRect(texels, x, y, width, height, std::span<std::uint8_t>(indices));
  return indices;
}

}  // namespace kamata::assets::gs
