#pragma once
// The grid the depth of field blurs on (docs/behaviour/depth-of-field.md 4): one texel per pixel of the original's field. The picture is the 4:3 screen of 640 columns by 480 rows at the output's height
// (horizontal-plus), and a field row is two rows of the 448 the original keeps (its 224 field lines): a column is `height / 480` render pixels and a field row `height / 224`, times the screen fill's zoom.
// The cell is that pixel, at least one render pixel; the kernel's step is one texel, or the original's spacing when it is below one render pixel. Pure; computed in double so that a whole number of texels
// does not come out one more from a float's rounding.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace kamata::render {

struct DofGrid {
  float cellX = 1.0f, cellY = 1.0f;   // one texel of the small picture, in render pixels
  float stepX = 1.0f, stepY = 1.0f;   // the kernel's spacing, in texels
  std::uint32_t width = 0, height = 0;  // the small picture's size in texels
};

inline DofGrid dofGridOf(std::uint32_t width, std::uint32_t height, float scale) {
  constexpr double kColumnsPerHeight = 480.0, kFieldRows = 224.0, kSlack = 1e-6;
  const double spacingX = static_cast<double>(height) / kColumnsPerHeight * scale, spacingY = static_cast<double>(height) / kFieldRows * scale;
  const double cellX = std::max(spacingX, 1.0), cellY = std::max(spacingY, 1.0);
  const auto texels = [&](std::uint32_t length, double cell) { return static_cast<std::uint32_t>(std::max(1.0, std::ceil(static_cast<double>(length) / cell - kSlack))); };
  DofGrid g;
  g.cellX = static_cast<float>(cellX);
  g.cellY = static_cast<float>(cellY);
  g.stepX = static_cast<float>(spacingX / cellX);
  g.stepY = static_cast<float>(spacingY / cellY);
  g.width = texels(width, cellX);
  g.height = texels(height, cellY);
  return g;
}

}  // namespace kamata::render
