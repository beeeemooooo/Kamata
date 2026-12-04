#include "render/frontend/rt_probe_set.h"

#include <algorithm>
#include <cmath>

#include "core/trig.h"

namespace kamata::render {

namespace {

constexpr float kGoldenAngle = 2.39996322972865f;
constexpr float kAxis[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};

// A hash of an index to [0, 1) (a PCG step).
float unitHash(std::uint32_t v) {
  const std::uint32_t s = v * 747796405u + 2891336453u;
  const std::uint32_t w = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u;
  return static_cast<float>(((w >> 22u) ^ w) >> 8) * (1.0f / 16777216.0f);
}

}  // namespace

std::vector<RtProbeRay> makeProbeRays(unsigned count) {
  std::vector<RtProbeRay> rays(count);
  const float n = static_cast<float>(count);
  for (unsigned i = 0; i < count; ++i) {
    // Height in equal slices of the sphere's area, jittered inside its slice; the azimuth steps by the golden angle, jittered by a fraction of a step.
    const float z = std::clamp(1.0f - 2.0f * (static_cast<float>(i) + 0.15f + 0.7f * unitHash(i * 2u)) / n, -1.0f, 1.0f);
    const float phi = (static_cast<float>(i) + 0.5f * (unitHash(i * 2u + 1u) - 0.5f)) * kGoldenAngle;
    const float r = std::sqrt(std::max(1.0f - z * z, 0.0f));
    rays[i].direction[0] = r * core::gameCos(phi);   // (the game's own sine and cosine, not the host's libm: the table goes to the GPU and must be the same on every compiler)
    rays[i].direction[1] = r * core::gameSin(phi);
    rays[i].direction[2] = z;
  }
  for (unsigned k = 0; k < 6; ++k) {
    float total = 0.0f;
    for (RtProbeRay& ray : rays) {
      ray.weight[k] = std::max(ray.direction[0] * kAxis[k][0] + ray.direction[1] * kAxis[k][1] + ray.direction[2] * kAxis[k][2], 0.0f);
      total += ray.weight[k];
    }
    if (total > 0.0f) {
      for (RtProbeRay& ray : rays) ray.weight[k] /= total;
    }
  }
  return rays;
}

RtAmbientCube reduceProbe(std::span<const RtProbeRay> rays, std::span<const std::array<float, 3>> radiance) {
  RtAmbientCube cube;
  const std::size_t n = std::min(rays.size(), radiance.size());
  for (unsigned k = 0; k < 6; ++k) {
    for (std::size_t i = 0; i < n; ++i) {
      for (unsigned c = 0; c < 3; ++c) cube.face[k][c] += rays[i].weight[k] * radiance[i][c];
    }
  }
  return cube;
}

std::array<float, 3> probeLightFor(const RtAmbientCube& cube, const float normal[3]) {
  std::array<float, 3> light = {0.0f, 0.0f, 0.0f};
  for (unsigned axis = 0; axis < 3; ++axis) {
    const float w = normal[axis] * normal[axis];
    const unsigned face = axis * 2 + (normal[axis] >= 0.0f ? 0u : 1u);
    for (unsigned c = 0; c < 3; ++c) light[c] += w * cube.face[face][c];
  }
  return light;
}

std::vector<float> probeTable(std::span<const RtProbeRay> rays) {
  std::vector<float> table(rays.size() * 12, 0.0f);
  for (std::size_t i = 0; i < rays.size(); ++i) {
    float* row = &table[i * 12];
    for (unsigned c = 0; c < 3; ++c) row[c] = rays[i].direction[c];
    for (unsigned k = 0; k < 4; ++k) row[4 + k] = rays[i].weight[k];
    row[8] = rays[i].weight[4];
    row[9] = rays[i].weight[5];
  }
  return table;
}

}  // namespace kamata::render
