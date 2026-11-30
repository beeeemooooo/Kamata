#include "assets/menu/menu_race_tables.h"

namespace kamata::assets {

core::Outcome<MenuRaceTables> readMenuRaceTables(const ExecutableImage& image, const MenuRaceRelease& release) {
  using Result = core::Outcome<MenuRaceTables>;
  if (release.glyphCount == 0 || release.ringSteps == 0) return Result::failure("the race-side tables: the release names none");
  ImageReader reader(image);
  MenuRaceTables tables;
  for (std::uint32_t i = 0; i < release.glyphCount; ++i) tables.glyphAdvances.push_back(reader.s32(release.glyphAdvances + 4 * i));
  for (std::uint32_t i = 0; i < release.ringSteps; ++i) tables.ringCosines.push_back(static_cast<std::int16_t>(reader.u16(release.ringCosines + 2 * i)));
  tables.letterSqueeze = reader.f32(release.letterSqueeze);
  if (const core::Status read = reader.status(); !read.ok()) return Result::failure("the race-side tables: " + read.error);
  return Result::success(std::move(tables));
}

}  // namespace kamata::assets
