#include "render/frontend/detail/glow_lamp.h"

#include <algorithm>
#include <cmath>

namespace kamata::render::detail {

namespace {

// The grey every lit vertex of the glow has (0x80: one, as a texture's modulating colour) and the blue of the ring's rim (0x50).
constexpr float kRimBlue = 80.0f / 128.0f;
// A lamp is 13 + 6 x 4 + 13 vertices and 36 triangles.
constexpr std::size_t kLampVertices = 50, kLampIndices = 108;

// One lamp's 36 triangles (docs/behaviour/car-lamp-glow.md 4): the soft star, the six spikes and the ring, every vertex sampling the disc at its rim's point of the same angle. A vertex's colour is its modulating
// colour times the disc's, which is carried in the halo vertex's disc colour (the disc's colour over 255; the modulating colour's grey is one, the star's black rim nothing, the ring's rim warm).
void addLamp(EffectGeometry& effects, const Eye& eye, const GlowTables& tables, const Seen& at, const Placed& centre, float depth, float scale, const GlowShape& shape) {
  const float clipPerColumn = (2.0f / kColumns) * (kReferenceAspect / eye.aspect), clipPerLine = 2.0f / kFieldLines;
  HaloVertex h{};
  h.z = depth;
  h.centreColumn = kHalfColumns + at.column;
  h.centreLine = kHalfFieldLines + at.line;
  h.scale = kGlowDiscRadius * scale;
  h.centreX = (centre.x * 0.5f + 0.5f) * eye.width;
  h.centreY = (0.5f - centre.y * 0.5f) * eye.height;
  h.discAlpha = shape.discAlpha * kAlphaOne;
  constexpr std::array<float, 3> kGrey = {1.0f, 1.0f, 1.0f}, kBlack = {0.0f, 0.0f, 0.0f}, kWarm = {1.0f, 1.0f, kRimBlue};
  const auto vertex = [&](const std::array<float, 2>& point, const std::array<float, 2>& rim, const std::array<float, 3>& tint, float alpha) {
    HaloVertex v = h;
    v.x = centre.x + point[0] * scale * clipPerColumn;
    v.y = centre.y - point[1] * scale * clipPerLine;
    v.discU = rim[0] * scale;
    v.discV = rim[1] * scale;
    for (std::size_t c = 0; c < 3; ++c) v.disc[c] = tint[c] * shape.discColour[c];
    v.alpha = alpha;
    addHaloVertex(effects, v);
    return static_cast<std::uint32_t>(effects.vertices.size() - 1);
  };
  constexpr std::array<float, 2> kZero = {0.0f, 0.0f};
  const auto fan = [&](const std::array<std::array<float, 2>, 13>& outline, float centreAlpha, const std::array<float, 3>& rimTint) {
    const std::uint32_t first = vertex(kZero, kZero, kGrey, centreAlpha);
    for (std::size_t i = 0; i < 12; ++i) vertex(outline[i], tables.disc[i], rimTint, 0.0f);
    for (std::uint32_t i = 0; i < 12; ++i) {
      effects.indices.push_back(first);
      effects.indices.push_back(first + 1 + i);
      effects.indices.push_back(first + 1 + (i + 1) % 12);
    }
  };
  fan(tables.star, shape.starAlpha, kBlack);
  // The spikes at the odd points: the star's tip there (black, sampling the disc's centre), its two neighbours and the centre, which samples the disc's rim at the tip's angle.
  for (std::size_t i = 1; i < 12; i += 2) {
    const std::uint32_t tip = vertex(tables.star[i], kZero, kBlack, 0.0f);
    const std::uint32_t before = vertex(tables.star[i - 1], tables.disc[i - 1], kGrey, 0.0f);
    const std::uint32_t middle = vertex(kZero, tables.disc[i], kGrey, shape.starAlpha);
    const std::uint32_t after = vertex(tables.star[i + 1], tables.disc[i + 1], kGrey, 0.0f);
    for (const std::uint32_t k : {tip, before, middle, tip, middle, after}) effects.indices.push_back(k);
  }
  fan(tables.ring, shape.ringAlpha, kWarm);
}

}  // namespace

core::Status addGlow(EffectGeometry& effects, const Eye& eye, const GlowTables& tables, const std::array<float, 3>& at, const std::array<float, 3>& depthPoint, const GlowShape& shape, int repeats) {
  // The lamp's pixel and scale are its place's; its depth is the depth point's. Drawn when the place is before the eye and inside the picture.
  const float world[3] = {at[0], at[1], at[2]}, pushed[3] = {depthPoint[0], depthPoint[1], depthPoint[2]};
  const Seen seenAt = seen(eye, world);
  if (!(seenAt.depth > 0.0f) || !(std::fabs(seenAt.column) < kHalfColumns && std::fabs(seenAt.line) < kHalfFieldLines)) return core::done();
  const Seen depthAt = seen(eye, pushed);
  if (!(depthAt.depth > 0.0f)) return core::done();
  const std::size_t copies = static_cast<std::size_t>(repeats);
  if (effects.vertices.size() + kLampVertices > kMaxEffectVertices || effects.indices.size() + copies * kLampIndices > kMaxEffectIndices) {
    return core::failed("the lamp glow needs more effect geometry than a frame holds");
  }
  const float scale = std::max(eye.focal / seenAt.depth * shape.sizeMul, shape.sizeMin);
  const std::size_t firstIndex = effects.indices.size();
  addLamp(effects, eye, tables, seenAt, place(eye, world), place(eye, pushed).z, scale, shape);
  const std::size_t lastIndex = effects.indices.size();
  for (std::size_t copy = 1; copy < copies; ++copy) {
    for (std::size_t i = firstIndex; i < lastIndex; ++i) effects.indices.push_back(effects.indices[i]);
  }
  return core::done();
}

}  // namespace kamata::render::detail
