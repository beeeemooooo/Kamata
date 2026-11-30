#include "assets/menu/ending_textures.h"

#include <algorithm>
#include <string>

#include "assets/r5_pack.h"

namespace kamata::assets {

core::Outcome<EndingTextures> readEndingTexturesFromPack(std::span<const std::uint8_t> pack) {
  using Result = core::Outcome<EndingTextures>;
  EndingTextures out;
  for (const auto& [index, picture] : {std::pair{kEndingCardSection, &out.cards}, std::pair{kEndingRollSection, &out.roll}}) {
    auto section = r5PackSection(pack, index);
    if (!section.ok()) return Result::failure("the ending's texture " + std::to_string(index) + ": " + section.error);
    auto read = readChainPicture(section.value, "the ending's texture " + std::to_string(index));
    if (!read.ok()) return Result::failure(read.error);
    *picture = std::move(read.value);
    if (index == kEndingCardSection) {
      auto cells = readChainCells(section.value, "the ending's texture " + std::to_string(index));
      if (!cells.ok()) return Result::failure(cells.error);
      out.cardCells = std::move(cells.value);
    }
  }
  return Result::success(std::move(out));
}

core::Outcome<RgbaSheet> endingFontSheet(const PackedPicture& texture, const HudFont& font) {
  using Result = core::Outcome<RgbaSheet>;
  constexpr std::uint64_t kTex0BlockMask = 0x3FFFu;   // TEX0's TBP0 (bits 0 to 13) and CBP (bits 37 to 50) are 14-bit block numbers
  constexpr unsigned kTex0PaletteShift = 37;
  const std::uint32_t base = static_cast<std::uint32_t>(font.texture & kTex0BlockMask);
  const std::uint32_t palette = static_cast<std::uint32_t>((font.texture >> kTex0PaletteShift) & kTex0BlockMask);
  if (font.cellsPerRow <= 0 || font.cellWidth <= 0 || font.cellHeight <= 0) return Result::failure("font " + std::to_string(font.id) + " has no grid");
  const std::uint32_t width = static_cast<std::uint32_t>(font.cellsPerRow * font.cellWidth);
  const std::uint32_t rows = (static_cast<std::uint32_t>(kFontCharacters) + static_cast<std::uint32_t>(font.cellsPerRow) - 1) / static_cast<std::uint32_t>(font.cellsPerRow);
  const std::uint32_t height = rows * static_cast<std::uint32_t>(font.cellHeight);
  const std::uint32_t u = static_cast<std::uint32_t>(font.u), v = static_cast<std::uint32_t>(font.v);
  for (const PackedCell& cell : texture.cells) {
    if (cell.block != base || cell.paletteBlock != palette || u < cell.x || v < cell.y || u + width > cell.x + cell.width || v + height > cell.y + cell.height) continue;
    RgbaSheet out;
    out.width = width;
    out.height = height;
    out.rgba.resize(std::size_t{width} * height * 4);
    for (std::uint32_t row = 0; row < height; ++row)
      std::copy_n(texture.sheet.rgba.begin() + (std::size_t{v + row} * texture.sheet.width + u) * 4, std::size_t{width} * 4, out.rgba.begin() + std::size_t{row} * width * 4);
    return Result::success(std::move(out));
  }
  return Result::failure("no cell of the texture holds font " + std::to_string(font.id) + "'s grid");
}

}  // namespace kamata::assets
