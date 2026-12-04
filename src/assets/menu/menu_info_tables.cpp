#include "assets/menu/menu_info_tables.h"

#include <algorithm>

namespace kamata::assets {

namespace {

constexpr std::uint32_t kGlyphTable = 0x32B1E8, kAdvanceTable = 0x307330, kGlyphsMax = 0x200;
constexpr std::uint32_t kHintSprites = 0x316B00;

}  // namespace

core::Outcome<InfoGlyphTables> readInfoGlyphTables(const ExecutableImage& image) {
  using Result = core::Outcome<InfoGlyphTables>;
  ImageReader reader(image);
  InfoGlyphTables tables;
  std::uint16_t highest = 0;
  for (std::uint32_t i = 0; i < kInfoGlyphCharacters; ++i) {
    tables.glyph[i] = reader.u16(kGlyphTable + i * 4);   // the low halfword of the table's 4-byte entry
    highest = std::max(highest, tables.glyph[i]);
  }
  tables.advance.resize(std::min<std::uint32_t>(static_cast<std::uint32_t>(highest) + 1u, kGlyphsMax));
  for (std::size_t g = 0; g < tables.advance.size(); ++g) tables.advance[g] = reader.u16(kAdvanceTable + static_cast<std::uint32_t>(g) * 2);
  if (const core::Status status = reader.status(); !status.ok()) return Result::failure("the information line's glyph tables: " + status.error);
  return Result::success(std::move(tables));
}

core::Outcome<std::array<std::uint32_t, 9>> readHintSprites(const ExecutableImage& image) {
  using Result = core::Outcome<std::array<std::uint32_t, 9>>;
  ImageReader reader(image);
  std::array<std::uint32_t, 9> ids{};
  for (std::size_t i = 0; i < ids.size(); ++i) ids[i] = reader.u32(kHintSprites + static_cast<std::uint32_t>(i) * 4);
  if (const core::Status status = reader.status(); !status.ok()) return Result::failure("the hint strip's sprites: " + status.error);
  return Result::success(ids);
}

}  // namespace kamata::assets
