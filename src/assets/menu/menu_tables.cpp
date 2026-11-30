#include "assets/menu/menu_tables.h"

#include <string>

#include "assets/r5_pack.h"
#include "assets/release.h"

namespace kamata::assets {
namespace {

// A string with its terminator, the rest of `out` zero.
template <typename Array>
void readName(ImageReader& reader, std::uint32_t at, Array& out) {
  bool ended = false;
  for (std::size_t i = 0; i < out.size(); ++i) {
    const std::uint8_t c = ended ? std::uint8_t{0} : reader.u8(at + static_cast<std::uint32_t>(i));
    out[i] = c;
    if (c == 0) ended = true;
  }
}

}  // namespace

core::Outcome<MenuTableData> readMenuTables(const ExecutableImage& image, const ReleaseInfo& release) {
  using Result = core::Outcome<MenuTableData>;
  const MenuTableRelease& a = release.menu.tables;
  ImageReader reader(image);
  MenuTableData t;
  for (std::size_t i = 0; i < t.gauge.size(); ++i) t.gauge[i] = reader.s32(a.gauge + static_cast<std::uint32_t>(i) * 4);
  t.gaugeDivisor = reader.f32(a.gaugeDivider);
  for (std::size_t row = 0; row < kMenuHintRows; ++row) {
    for (std::size_t i = 0; i < kMenuHintWords; ++i) t.hintSprites[row][i] = reader.u32(a.hintSprites + static_cast<std::uint32_t>(row * kMenuHintWords + i) * 4);
  }
  for (std::size_t b = 0; b < t.profileAdvance.size(); ++b) {
    t.profileAdvance[b] = reader.f32(a.glyphAdvance + static_cast<std::uint32_t>(static_cast<std::int32_t>(static_cast<std::int8_t>(b)) * 4));
  }
  t.profileScale = reader.f32(a.profileScale);
  for (std::size_t font = 0; font < kMenuTextFonts; ++font) {
    for (std::size_t c = 0; c < kMenuTextCells; ++c) t.textAdvance[font][c] = static_cast<std::int8_t>(reader.u8(a.textAdvance + static_cast<std::uint32_t>(font * kMenuTextCells + c)));
    t.textNarrow[font] = reader.u16(a.textNarrow + static_cast<std::uint32_t>(font) * 2);
  }
  for (std::size_t i = 0; i < t.keyboard.size(); ++i) t.keyboard[i] = reader.u8(a.keyboard + static_cast<std::uint32_t>(i));
  readName(reader, a.defaultTeam, t.defaultTeamName);
  readName(reader, a.defaultDriver, t.defaultDriverName);
  for (std::size_t preset = 0; preset < kMenuPresets; ++preset) {
    for (std::size_t i = 0; i < kMenuPresetBytes; ++i) t.teamPresets[preset][i] = reader.u8(a.presets + static_cast<std::uint32_t>(preset * kMenuPresetBytes + i));
  }
  for (std::size_t row = 0; row < kMenuCarRows; ++row) {
    for (std::size_t column = 0; column < kMenuCarRowHalves; ++column) t.carRows[row][column] = reader.u16(a.carTable + static_cast<std::uint32_t>(row * 12 + column * 2));
  }
  for (std::size_t i = 0; i < t.statusSpinner.size(); ++i) t.statusSpinner[i] = reader.u8(a.spinner + static_cast<std::uint32_t>(i));
  if (const core::Status read = reader.status(); !read.ok()) return Result::failure("the menus' tables: " + read.error);
  if (!(t.gaugeDivisor > 0.0f)) return Result::failure("the menus' tables: the gauge's divisor is not a positive number");
  return Result::success(std::move(t));
}

core::Outcome<std::vector<std::vector<std::uint8_t>>> readMenuLayoutSections(GameFiles& game) {
  using Result = core::Outcome<std::vector<std::vector<std::uint8_t>>>;
  const std::uint32_t entry = game.release().menu.layoutEntry;
  const auto bytes = game.archive().readUnpacked(entry);
  if (!bytes.ok()) return Result::failure("the menus' layout entry " + std::to_string(entry) + ": " + bytes.error);
  const auto count = r5PackSectionCount(bytes.value);
  if (!count.ok()) return Result::failure("the menus' layout entry " + std::to_string(entry) + ": " + count.error);
  std::vector<std::vector<std::uint8_t>> sections;
  for (std::uint32_t k = 0; k < count.value; ++k) {
    const auto section = r5PackSection(bytes.value, k);
    if (!section.ok()) return Result::failure("the menus' layout entry " + std::to_string(entry) + ": " + section.error);
    sections.emplace_back(section.value.begin(), section.value.end());
  }
  return Result::success(std::move(sections));
}

}  // namespace kamata::assets
