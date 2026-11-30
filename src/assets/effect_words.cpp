#include "assets/effect_words.h"

#include <cmath>

namespace kamata::assets {

core::Outcome<EffectWords> readEffectWords(const ExecutableImage& image, const ReleaseInfo& release) {
  ImageReader reader(image);
  const std::uint32_t gp = release.loader.globalPointer;
  const EffectsRelease& at = release.effects;
  EffectWords out;
  out.sparkSidewaysDivisor = reader.f32(gp - at.sparkSidewaysDivisor);
  out.sparkVerticalDivisor = reader.f32(gp - at.sparkVerticalDivisor);
  out.sparkVerticalOffset = reader.f32(gp - at.sparkVerticalOffset);
  out.sparkGravity = reader.f32(gp - at.sparkGravity);
  out.sparkVelocityFloor = reader.f32(gp - at.sparkVelocityFloor);
  out.referenceFocal = reader.f32(gp - at.referenceFocal);
  if (!reader.status().ok()) return core::Outcome<EffectWords>::failure(reader.status().error);
  for (const float word : {out.sparkSidewaysDivisor, out.sparkVerticalDivisor, out.sparkVerticalOffset, out.sparkGravity, out.sparkVelocityFloor, out.referenceFocal}) {
    if (!std::isfinite(word)) return core::Outcome<EffectWords>::failure("a word of the effects' constants is not a finite number");
  }
  if (!(out.sparkSidewaysDivisor > 0.0f && out.sparkVerticalDivisor > 0.0f && out.referenceFocal > 0.0f)) {
    return core::Outcome<EffectWords>::failure("a divisor or the reference focal length of the effects' constants is not positive");
  }
  return core::Outcome<EffectWords>::success(out);
}

}  // namespace kamata::assets
