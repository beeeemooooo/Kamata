#include "render/hud_pass/scale/hud_bands.h"

#include <algorithm>

namespace kamata::render {

bool hudResolveBands(const Layer2d& layer, std::uint32_t width, std::uint32_t height, HudBands& bands) {
  bands.count = 0;
  constexpr std::size_t kMostQuads = 4 * kMostHudBands;
  if (!layer.triangles.empty() || layer.quads.size() > kMostQuads) return false;
  std::array<HudRows, kMostQuads> found{};
  std::size_t foundCount = 0;
  for (const Quad2d& quad : layer.quads) {
    if (quad.angle != 0.0f) return false;
    const HudRows rows = hudShownRows(std::min(quad.y, quad.y + quad.height), std::max(quad.y, quad.y + quad.height), static_cast<float>(width), static_cast<float>(height), layer.width);
    if (rows.end != rows.first) found[foundCount++] = rows;
  }
  std::sort(found.begin(), found.begin() + static_cast<std::ptrdiff_t>(foundCount), [](const HudRows& a, const HudRows& b) { return a.first < b.first; });
  std::size_t kept = 0;
  for (std::size_t i = 0; i < foundCount; ++i) {
    if (kept != 0 && found[i].first <= found[kept - 1].end) found[kept - 1].end = std::max(found[kept - 1].end, found[i].end);
    else found[kept++] = found[i];
  }
  if (kept > kMostHudBands) return false;
  std::uint32_t covered = 0;
  for (std::size_t i = 0; i < kept; ++i) covered += found[i].end - found[i].first;
  if (covered * 2 > height) return false;
  std::copy_n(found.begin(), kept, bands.rows.begin());
  bands.count = kept;
  return true;
}

}  // namespace kamata::render
