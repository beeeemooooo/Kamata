#include "assets/texture/course_texture_reader.h"

#include <algorithm>
#include <string>

#include "assets/texture/indexed_readback.h"

namespace kamata::assets {
namespace {

constexpr std::uint32_t kLargestSizeLog2 = 10;
constexpr std::uint32_t kPaletteEntries = 16;
constexpr std::uint32_t kLargestPaletteOffset = 15;  // groups of 16 entries inside the 256-entry palette buffer
constexpr std::uint32_t kBlocksInMemory = gs::kMemoryBytes / gs::kBlockBytes;
constexpr std::uint32_t kSmallestBufferWidth = 2;  // in units of 64 texels: a page of 4-bit texels is 128 wide
constexpr std::uint32_t kTexelsPerBlock = 512;
constexpr unsigned kLargestExtraLevels = 10;

core::Outcome<CourseTexture> failure(const std::string& what) { return core::Outcome<CourseTexture>::failure("course texture: " + what); }

}  // namespace

std::uint32_t levelBlocks(const LevelPlacement& level) { return std::max(1u, (level.width * level.height + kTexelsPerBlock - 1) / kTexelsPerBlock); }

std::vector<LevelPlacement> courseTextureLevels(const geometry::TextureKey& key, unsigned extraLevels) {
  std::vector<LevelPlacement> levels;
  std::uint32_t base = key.base, bufferWidth = key.bufferWidth;
  for (unsigned level = 0; level <= extraLevels; ++level) {
    const LevelPlacement placed{base, bufferWidth, std::max(1u, (1u << key.widthLog2) >> level), std::max(1u, (1u << key.heightLog2) >> level)};
    levels.push_back(placed);
    base += levelBlocks(placed);
    bufferWidth = std::max(kSmallestBufferWidth, bufferWidth / 2);
  }
  return levels;
}

core::Outcome<CourseTexture> readCourseTexture(const gs::ImageMemory& memory, const geometry::TextureKey& key, unsigned extraLevels) {
  // The menus' engines (K8 R1 part 4) are 8-bit: 256 texels of a block of 256 bytes, a palette of 256 entries (the offset must be 0), one level.
  const bool eightBit = key.format == geometry::TexelFormat::Indexed8;
  if (key.format != geometry::TexelFormat::Indexed4 && !eightBit) return failure("the texture is not 4-bit or 8-bit indexed");
  if (key.paletteFormat != geometry::PaletteFormat::Rgba32) return failure("a palette that is not 32-bit colour");
  if (key.paletteLinear) return failure("a palette in the second layout (CSM2)");
  if (key.paletteOffset > (eightBit ? 0u : kLargestPaletteOffset)) return failure("a palette offset of " + std::to_string(key.paletteOffset) + " groups of 16 entries (at most " + (eightBit ? "0 for 8-bit" : "15") + ")");
  if (key.widthLog2 > kLargestSizeLog2 || key.heightLog2 > kLargestSizeLog2) return failure("a texture larger than 1024 texels");
  if (key.bufferWidth == 0 || key.bufferWidth % 2 != 0) return failure("a buffer width a 4-bit texture cannot have");
  if (extraLevels > kLargestExtraLevels) return failure("more mip levels than a texture of 1024 texels has");
  if (eightBit && extraLevels != 0) return failure("an 8-bit texture with mip levels");

  const std::uint32_t firstEntry = std::uint32_t{key.paletteOffset} * 16;
  const std::uint32_t entries = eightBit ? 256 : kPaletteEntries;
  for (std::uint32_t entry = 0; entry < entries; ++entry) {
    if (gs::paletteEntryBlock(key.paletteBase, firstEntry + entry) >= kBlocksInMemory) return failure("the palette at block " + std::to_string(key.paletteBase) + " runs past the end of the memory");
  }
  const auto palette = gs::readPalette(memory, key.paletteBase, firstEntry, entries);

  CourseTexture out;
  const std::vector<LevelPlacement> levels = courseTextureLevels(key, extraLevels);
  for (std::size_t level = 0; level < levels.size(); ++level) {
    const LevelPlacement& placed = levels[level];
    const std::uint32_t blocks = eightBit ? std::max(1u, placed.width * placed.height / (kTexelsPerBlock / 2)) : levelBlocks(placed);
    if (placed.base + blocks > kBlocksInMemory) return failure("the texels of level " + std::to_string(level) + " from block " + std::to_string(placed.base) + " run past the end of the memory");
    CpuTexture texture;
    texture.width = placed.width;
    texture.height = placed.height;
    texture.indexed = true;
    texture.palette = palette;
    texture.indices = gs::readIndices(memory, gs::PixelBuffer{placed.base, placed.bufferWidth, eightBit ? gs::PixelFormat::T8 : gs::PixelFormat::T4}, placed.width, placed.height);
    out.levels.push_back(std::move(texture));
  }
  return core::Outcome<CourseTexture>::success(std::move(out));
}

}  // namespace kamata::assets
