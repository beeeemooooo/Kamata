#include "assets/logo_words.h"

#include <cmath>

namespace kamata::assets {

core::Outcome<LogoWords> readLogoWords(const ExecutableImage& image, const ReleaseInfo& release) {
  ImageReader reader(image);
  const std::uint32_t gp = release.loader.globalPointer;
  const LogoRelease& at = release.logo;
  LogoWords out;
  out.anchorY = reader.f32(gp - at.anchorY);
  out.expansion = reader.f32(gp - at.expansion);
  out.partStartAngle = reader.f32(gp - at.partStartAngle);
  out.partSweepAngle = reader.f32(gp - at.partSweepAngle);
  std::int16_t y = 0;
  for (std::uint32_t i = 0; i < out.letterX.size(); ++i) {
    out.letterX[i] = static_cast<std::int16_t>(reader.u16(at.letterTable + 4 * i));
    const auto row = static_cast<std::int16_t>(reader.u16(at.letterTable + 4 * i + 2));
    if (i == 0) y = row;
    else if (row != y) return core::Outcome<LogoWords>::failure("the logo's letters are not on one row");
  }
  out.letterY = y;
  if (!reader.status().ok()) return core::Outcome<LogoWords>::failure(reader.status().error);
  for (const float word : {out.anchorY, out.expansion, out.partStartAngle, out.partSweepAngle}) {
    if (!std::isfinite(word)) return core::Outcome<LogoWords>::failure("a word of the logo's constants is not a finite number");
  }
  if (!(out.expansion > 0.0f)) return core::Outcome<LogoWords>::failure("the logo's expansion is not positive");
  return core::Outcome<LogoWords>::success(out);
}

core::Outcome<LogoSceneWords> readLogoSceneWords(const ExecutableImage& image, const ReleaseInfo& release) {
  ImageReader reader(image);
  const std::uint32_t gp = release.loader.globalPointer;
  const LogoRelease& at = release.logo;
  LogoSceneWords out;
  out.focal = reader.f32(gp - at.cameraFocal);
  out.yScale = reader.f32(gp - at.cameraYScale);
  if (!reader.status().ok()) return core::Outcome<LogoSceneWords>::failure(reader.status().error);
  for (const float word : {out.focal, out.yScale}) {
    if (!std::isfinite(word)) return core::Outcome<LogoSceneWords>::failure("a word of the logo's scene is not a finite number");
  }
  if (!(out.focal > 0.0f) || !(out.yScale > 0.0f)) return core::Outcome<LogoSceneWords>::failure("the logo's focal length or vertical scale is not positive");
  return core::Outcome<LogoSceneWords>::success(out);
}

}  // namespace kamata::assets
