#include "render/hud/hud_coverage.h"

#include <algorithm>
#include <cstddef>
#include <string>

namespace kamata::render::hud {

HudCoverage measureHudCoverage(std::span<const std::uint8_t> rgba, std::uint32_t width, std::uint32_t height) {
  HudCoverage coverage;
  if (width == 0 || height == 0 || rgba.size() != static_cast<std::size_t>(width) * height * 4) return coverage;
  coverage.width = width;
  coverage.height = height;
  coverage.left = width;
  coverage.top = height;
  for (std::uint32_t y = 0; y < height; ++y) {
    const std::uint8_t* row = rgba.data() + static_cast<std::size_t>(y) * width * 4;
    for (std::uint32_t x = 0; x < width; ++x) {
      const std::uint8_t alpha = row[x * 4 + 3];
      if (alpha == 0) continue;
      ++coverage.covered;
      if (alpha == 255) ++coverage.opaque;
      (x < width / 2 ? coverage.leftCovered : coverage.rightCovered) += 1;
      coverage.left = std::min(coverage.left, x);
      coverage.top = std::min(coverage.top, y);
      coverage.right = std::max(coverage.right, x);
      coverage.bottom = std::max(coverage.bottom, y);
    }
  }
  if (coverage.covered == 0) coverage.left = coverage.top = 0;
  return coverage;
}

core::Status checkHudCoverage(const HudCoverage& c) {
  if (c.width == 0 || c.height == 0) return core::failed("the HUD target's bytes do not match its size");
  const std::uint64_t pixels = std::uint64_t{c.width} * c.height;
  if (c.covered == 0) return core::failed("the HUD target is empty: no pixel has any alpha (the pass did not draw, or the target was not the one drawn into)");
  if (c.covered * 1000 < pixels * kMinCoveredPerMille) {
    return core::failed("the HUD covers " + std::to_string(c.covered) + " of " + std::to_string(pixels) + " pixels, under " + std::to_string(kMinCoveredPerMille) + " per mille");
  }
  if (c.covered * 1000 > pixels * kMaxCoveredPerMille) {
    return core::failed("the HUD covers " + std::to_string(c.covered) + " of " + std::to_string(pixels) + " pixels, over " + std::to_string(kMaxCoveredPerMille) + " per mille (a blend that went wrong)");
  }
  if (c.leftCovered == 0 || c.rightCovered == 0) return core::failed("the HUD covers only one half of the picture (the race HUD has panels on both sides)");
  if (c.opaque == 0) return core::failed("the HUD has no fully opaque pixel (the digits are opaque)");
  return core::done();
}

}  // namespace kamata::render::hud
