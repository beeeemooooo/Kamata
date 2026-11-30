#include "assets/hud/hud_fade_table.h"

#include <string>

namespace kamata::assets {

core::Outcome<HudFadeTable> readHudFadeTable(const ExecutableImage& image, const HudRelease& release) {
  using Result = core::Outcome<HudFadeTable>;
  ImageReader reader(image);
  HudFadeTable table{};
  for (std::uint32_t i = 0; i < kFadeSteps; ++i) table[i] = reader.s32(release.fadeRamp + 4 * i);
  if (!reader.status().ok()) return Result::failure(reader.status().error);
  if (table[kFadeSteps - 1] != kFadeFull) return Result::failure("the fade table at " + std::to_string(release.fadeRamp) + " ends in " + std::to_string(table[kFadeSteps - 1]) + ", not " + std::to_string(kFadeFull));
  return Result::success(table);
}

}  // namespace kamata::assets
