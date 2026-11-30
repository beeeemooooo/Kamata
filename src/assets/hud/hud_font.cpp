#include "assets/hud/hud_font.h"

#include <string>

namespace kamata::assets {
namespace {

constexpr std::int32_t kFirstOtherBranch = 0x65;   // `0x250458` takes fonts from 100 up another way (not ported)
constexpr std::int32_t kSlotModulus = 0xC, kSlotLimit = 0x15, kSlotShift = 9;
constexpr std::uint32_t kTextureRowBytes = 16;     // a font's row: the register (8 bytes), the corner (u, v), the grid's size
constexpr std::uint32_t kCornerU = 8, kCornerV = 10;

// The font's slot in the per-slot tables, as the routine takes it.
std::int32_t slotOf(std::int32_t id) { return id < kSlotLimit ? id % kSlotModulus : id - kSlotShift; }

}  // namespace

core::Outcome<HudFont> readHudFont(const ExecutableImage& image, const HudRelease& release, std::int32_t id) {
  using Result = core::Outcome<HudFont>;
  if (id < 0 || id >= kFirstOtherBranch) return Result::failure("HUD font " + std::to_string(id) + " is outside 0 to " + std::to_string(kFirstOtherBranch - 1));
  const std::uint32_t slot = static_cast<std::uint32_t>(slotOf(id));
  ImageReader reader(image);
  HudFont font;
  font.id = id;
  const std::uint32_t row = release.fontTextures + kTextureRowBytes * static_cast<std::uint32_t>(id);
  font.texture = static_cast<std::uint64_t>(reader.u32(row)) | (static_cast<std::uint64_t>(reader.u32(row + 4)) << 32);
  font.u = static_cast<std::int16_t>(reader.u16(row + kCornerU));
  font.v = static_cast<std::int16_t>(reader.u16(row + kCornerV));
  font.cellWidth = reader.u16(release.fontCellWidths + 2 * slot);
  font.cellHeight = reader.u16(release.fontCellHeights + 2 * slot);
  font.cellsPerRow = reader.u16(release.fontCellsPerRow + 2 * slot);
  for (std::uint32_t c = 0; c < kFontCharacters; ++c) font.advance[c] = reader.u8(release.fontAdvances + kFontCharacters * slot + c);
  if (!reader.status().ok()) return Result::failure(reader.status().error);
  if (font.cellWidth <= 0 || font.cellHeight <= 0 || font.cellsPerRow <= 0) return Result::failure("HUD font " + std::to_string(id) + " has no cells");
  return Result::success(font);
}

}  // namespace kamata::assets
