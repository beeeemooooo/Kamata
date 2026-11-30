#include "render/frontend/screen_draw.h"

#include "core/hash.h"
#include "core/value_hash.h"

namespace kamata::render {

namespace {

using core::mixValue;

// Each hasher unpacks its struct by structured binding, which names every member: a member added without its hasher stops the build. The size beside each is a second guard on the layout.
static_assert(sizeof(ScreenCorner) == 36);
std::uint64_t mixCorner(std::uint64_t h, const ScreenCorner& corner) {
  const auto& [x, y, s, t, q, red, green, blue, alpha] = corner;
  h = mixValue(mixValue(mixValue(mixValue(mixValue(h, x), y), s), t), q);
  return mixValue(mixValue(mixValue(mixValue(h, red), green), blue), alpha);
}

static_assert(sizeof(ScreenQuad) == 4 * 36 + 8);
std::uint64_t mixQuad(std::uint64_t h, const ScreenQuad& quad) {
  const auto& [corners, image, blend, filter, wrap] = quad;
  for (const ScreenCorner& corner : corners) h = mixCorner(h, corner);
  return mixValue(mixValue(mixValue(mixValue(h, image), static_cast<std::uint8_t>(blend)), static_cast<std::uint8_t>(filter)), static_cast<std::uint8_t>(wrap));
}

}  // namespace

std::uint64_t hashScreenDraw(const ScreenDraw& draw) {
  const auto& [quads, clipTop, clipBottom] = draw;
  std::uint64_t h = mixValue(core::kFnvOffset, kScreenDrawVersion);
  h = mixValue(h, static_cast<std::uint64_t>(quads.size()));
  for (const ScreenQuad& quad : quads) h = mixQuad(h, quad);
  if (clipTop != 0.0f || clipBottom != kScreenHeight) h = mixValue(mixValue(h, clipTop), clipBottom);
  return h;
}

ScreenQuad screenFill(float x0, float y0, float x1, float y1, float red, float green, float blue, float alpha, ScreenBlend blend) {
  ScreenQuad quad;
  const float xs[2] = {x0, x1}, ys[2] = {y0, y1};
  for (std::size_t i = 0; i < 4; ++i) quad.corners[i] = {xs[i & 1], ys[i >> 1], 0.0f, 0.0f, 1.0f, red, green, blue, alpha};
  quad.blend = blend;
  return quad;
}

}  // namespace kamata::render
