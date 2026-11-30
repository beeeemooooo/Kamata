#include "render/frontend/logo_draw.h"

#include "core/hash.h"
#include "core/value_hash.h"

namespace kamata::render {

namespace {

using core::mixValue;

// Each hasher unpacks its struct by structured binding, which names every member: a member added without its hasher stops the build. The size beside each is a second guard on the layout.
static_assert(sizeof(LogoColour) == 4);
std::uint64_t mixColour(std::uint64_t h, const LogoColour& colour) {
  const auto& [red, green, blue, alpha] = colour;
  return mixValue(mixValue(mixValue(mixValue(h, red), green), blue), alpha);
}

static_assert(sizeof(LogoPoint) == 16);
std::uint64_t mixPoint(std::uint64_t h, const LogoPoint& point) {
  const auto& [x, y, colour, fog] = point;
  return mixValue(mixColour(mixValue(mixValue(h, x), y), colour), fog);
}

static_assert(sizeof(LogoTriangle) == 28);
std::uint64_t mixTriangle(std::uint64_t h, const LogoTriangle& triangle) {
  const auto& [x0, y0, x1, y1, x2, y2, colour] = triangle;
  h = mixValue(mixValue(mixValue(h, x0), y0), x1);
  h = mixValue(mixValue(mixValue(h, y1), x2), y2);
  return mixColour(h, colour);
}

static_assert(sizeof(LogoSprite) == 44);
std::uint64_t mixSprite(std::uint64_t h, const LogoSprite& sprite) {
  const auto& [image, x0, y0, x1, y1, u0, v0, u1, v1, colour, additive] = sprite;
  h = mixValue(mixValue(mixValue(mixValue(mixValue(h, image), x0), y0), x1), y1);
  h = mixValue(mixValue(mixValue(mixValue(h, u0), v0), u1), v1);
  return mixValue(mixColour(h, colour), additive);
}

std::uint64_t mixPart(std::uint64_t h, const LogoPart& part) {
  const auto& [draw, rotationX, translationY, translationZ] = part;
  return mixValue(mixValue(mixValue(mixValue(h, draw), rotationX), translationY), translationZ);
}

}  // namespace

std::uint64_t hashLogoDraw(const LogoDraw& draw) {
  const auto& [triangles, parts, sprites, points, shade, feedbackAlpha] = draw;
  std::uint64_t h = mixValue(core::kFnvOffset, kLogoDrawVersion);
  h = mixValue(h, static_cast<std::uint64_t>(triangles.size()));
  for (const LogoTriangle& triangle : triangles) h = mixTriangle(h, triangle);
  for (const LogoPart& part : parts) h = mixPart(h, part);
  h = mixValue(h, static_cast<std::uint64_t>(sprites.size()));
  for (const LogoSprite& sprite : sprites) h = mixSprite(h, sprite);
  h = mixValue(h, static_cast<std::uint64_t>(points.size()));
  for (const LogoPoint& point : points) h = mixPoint(h, point);
  return mixValue(mixValue(h, shade), feedbackAlpha);
}

}  // namespace kamata::render
