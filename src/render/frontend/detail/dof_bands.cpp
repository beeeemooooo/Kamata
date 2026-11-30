#include "render/frontend/detail/dof_bands.h"

#include "core/convert.h"

namespace kamata::render::detail {

namespace {

constexpr std::array<std::uint32_t, kDofBandsPerSide> kBandAlpha = {15, 31, 63, 127};   // 0xFF >> 4, 3, 2 and 1

// The 24-bit depth value as the game holds a projected one: anything with a bit above the 24th (an arithmetic shift: a negative number too) becomes the largest.
std::uint32_t held(std::int32_t value) { return (value >> 24) != 0 ? kDofZMax : static_cast<std::uint32_t>(value); }

}  // namespace

DofProjection dofProjection(float nearDistance, float farDistance) {
  const float zMax = static_cast<float>(kDofZMax), zMin = static_cast<float>(kDofZMin);
  DofProjection p;
  p.c0 = (zMax * -nearDistance + zMin * farDistance) / (-nearDistance + farDistance);
  p.c1 = ((zMax - zMin) * nearDistance * farDistance) / (-nearDistance + farDistance);
  return p;
}

std::uint32_t dofDepthOf(const DofProjection& projection, float z) { return held(core::truncateToInt32(projection.c0 + projection.c1 / z)); }

float dofViewDistanceOf(const DofProjection& projection, std::uint32_t z) { return projection.c1 / (static_cast<float>(z) - projection.c0); }

DofOps farBand(std::uint32_t z0, std::uint32_t z1) {
  DofOps out;
  const std::uint32_t step = (z0 - z1) / 3;   // the unsigned difference and the unsigned division (divu)
  std::int64_t z = z0;                        // the game keeps the running depth in 64 bits
  for (std::uint32_t k = 0; k < kDofBandsPerSide;) {
    if (z < 1) {
      z = 1;
      if (k < kDofBandsPerSide - 1) k = kDofBandsPerSide - 1;   // a depth that has run out is held to 1 and the last test follows
    }
    out.op[out.count++] = {static_cast<std::uint32_t>(z), kBandAlpha[k]};
    ++k;
    z -= step;
  }
  return out;
}

DofOps nearBand(std::uint32_t z0, std::uint32_t z1) {
  DofOps out;
  if ((z0 >> 24) != 0) return out;
  const std::uint32_t step = (z1 - z0) / 3;
  std::uint32_t z = z0;
  for (std::uint32_t k = 0; k < kDofBandsPerSide; ++k) {
    out.op[out.count++] = {z, kBandAlpha[k]};
    z += step;
    if (k + 1 < kDofBandsPerSide && (z >> 24) != 0) break;
  }
  return out;
}

}  // namespace kamata::render::detail
