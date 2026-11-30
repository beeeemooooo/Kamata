#include "ui/cinematic/character_shot.h"

namespace kamata::ui {
namespace {

core::Vec4 direction(const std::array<float, kCharacterLightWords>& t, std::size_t at) {
  // `0x22D008` negates the first word (a double product with -1.0); `0x2CA8E8` multiplies the vector by -1.0 again and `0x2CA2E0` normalises it.
  const core::Vec4 stored{-t[at], t[at + 1], t[at + 2], 0.0f};
  return core::normalize({-1.0f * stored.x, -1.0f * stored.y, -1.0f * stored.z, 0.0f});
}

}  // namespace

view::CinematicLight characterLight(const std::array<float, kCharacterLightWords>& table) {
  view::CinematicLight out{};
  const core::Vec4 rows[3] = {direction(table, 0), direction(table, 3), direction(table, 6)};
  // `0x2CA318` transposes the matrix in place: the directions become the columns.
  out.basis.row[0].x = rows[0].x;
  out.basis.row[0].y = rows[1].x;
  out.basis.row[0].z = rows[2].x;
  out.basis.row[1].x = rows[0].y;
  out.basis.row[1].y = rows[1].y;
  out.basis.row[1].z = rows[2].y;
  out.basis.row[2].x = rows[0].z;
  out.basis.row[2].y = rows[1].z;
  out.basis.row[2].z = rows[2].z;
  for (std::size_t r = 0; r < 4; ++r) {
    const std::size_t at = 9 + 3 * r;
    out.colours.row[r] = {table[at] * 0.5f, table[at + 1] * 0.5f, table[at + 2] * 0.5f, 0.0f};
  }
  return out;
}

view::CinematicCharacterFacts characterFacts(const CharacterShotPlan& shot, std::uint32_t counter) {
  view::CinematicCharacterFacts facts;
  facts.carAnimation = shot.cars;
  if (!shot.character) return facts;
  facts.present = true;
  facts.animation = shot.animation;
  facts.frame = counter;
  facts.keyAnimation = shot.keyAnimation;
  facts.hasPhases = shot.hasPhases;
  facts.phases = shot.phases;
  const bool later = shot.hideLaterAt != 0 && counter > shot.hideLaterAt;
  facts.hidden = later ? shot.hideLater : shot.hide;
  facts.extraPassesOff = shot.extraPassesOff;
  facts.shadow = shot.shadow;
  facts.placement = shot.placement;
  if (shot.hasLight) facts.light = characterLight(shot.light);
  return facts;
}

}  // namespace kamata::ui
