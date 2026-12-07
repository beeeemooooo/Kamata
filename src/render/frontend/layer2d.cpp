#include "render/frontend/layer2d.h"

#include <cassert>

#include "core/hash.h"
#include "core/value_hash.h"

namespace kamata::render {

namespace {

using core::mixValue;

// Each hasher unpacks its struct by structured binding, which names every member: a member added to the struct stops the build until the
// hasher is changed with it. The size beside each is a second guard on the layout.
static_assert(sizeof(Rgba) == 16);
std::uint64_t mixRgba(std::uint64_t h, const Rgba& colour) {
  const auto& [red, green, blue, alpha] = colour;
  return mixValue(mixValue(mixValue(mixValue(h, red), green), blue), alpha);
}

static_assert(sizeof(Quad2d) == 68);
std::uint64_t mixQuad(std::uint64_t h, const Quad2d& quad) {
  const auto& [x, y, width, height, u0, v0, u1, v1, angle, pivotX, pivotY, texture, colour, blend, filter, alphaTest, alphaRef] = quad;
  h = mixValue(mixValue(mixValue(mixValue(h, x), y), width), height);
  h = mixValue(mixValue(mixValue(mixValue(h, u0), v0), u1), v1);
  h = mixValue(mixValue(mixValue(h, angle), pivotX), pivotY);
  h = mixValue(h, texture);
  h = mixValue(mixValue(mixRgba(h, colour), blend), filter);
  if (alphaTest != AlphaTest2d::Off) h = mixValue(mixValue(h, alphaTest), alphaRef);   // version 7: a quad without the test hashes as it did
  return h;
}

static_assert(sizeof(Triangle2d) == 108);
std::uint64_t mixTriangle(std::uint64_t h, const Triangle2d& triangle) {
  const auto& [x0, y0, x1, y1, x2, y2, colour0, colour1, colour2, blend, filter, texture, u0, v0, u1, v1, u2, v2, quadsBefore] = triangle;
  h = mixValue(mixValue(mixValue(h, x0), y0), x1);
  h = mixValue(mixValue(mixValue(h, y1), x2), y2);
  h = mixValue(mixRgba(mixRgba(mixRgba(h, colour0), colour1), colour2), blend);
  h = mixValue(mixValue(h, filter), texture);   // version 4
  h = mixValue(mixValue(mixValue(h, u0), v0), u1);
  h = mixValue(mixValue(mixValue(h, v1), u2), v2);
  return mixValue(h, quadsBefore);
}

}  // namespace

std::uint64_t hashLayer2d(const Layer2d& layer) {
  assert(withinCapacity(layer));
  assert(trianglesInOrder(layer));
  std::uint64_t h = mixValue(core::kFnvOffset, kLayer2dVersion);
  h = mixValue(h, layer.width);
  h = mixValue(h, static_cast<std::uint64_t>(layer.quads.size()));
  for (const Quad2d& quad : layer.quads) h = mixQuad(h, quad);
  h = mixValue(h, static_cast<std::uint64_t>(layer.triangles.size()));
  for (const Triangle2d& triangle : layer.triangles) h = mixTriangle(h, triangle);
  return h;
}

}  // namespace kamata::render
