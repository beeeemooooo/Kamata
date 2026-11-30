#include "render/frontend/screen_sprite.h"

#include <algorithm>
#include <utility>

namespace kamata::render {

bool spriteQuad(ScreenQuad& quad, SpriteCorner a, SpriteCorner b, float width, float height, float clipTop, float clipBottom) {
  if (a.x > b.x) std::swap(a.x, b.x), std::swap(a.u, b.u);
  if (a.y > b.y) std::swap(a.y, b.y), std::swap(a.v, b.v);
  if (!(b.x > a.x) || !(b.y > a.y)) return false;
  const float uPerPixel = (b.u - a.u) / (b.x - a.x), vPerRow = (b.v - a.v) / (b.y - a.y);
  const float top = std::max(a.y, clipTop), bottom = std::min(b.y, clipBottom);
  if (!(bottom > top)) return false;
  const float u0 = a.u - 0.5f * uPerPixel, u1 = b.u - 0.5f * uPerPixel;
  const float v0 = a.v + (top - a.y - 0.5f) * vPerRow, v1 = a.v + (bottom - a.y - 0.5f) * vPerRow;
  const float xs[2] = {a.x, b.x}, ys[2] = {top, bottom}, us[2] = {u0 / width, u1 / width}, vs[2] = {v0 / height, v1 / height};
  for (std::size_t i = 0; i < 4; ++i) {
    ScreenCorner& corner = quad.corners[i];
    corner.x = xs[i & 1];
    corner.y = ys[i >> 1];
    corner.s = us[i & 1];
    corner.t = vs[i >> 1];
    corner.q = 1.0f;
  }
  return true;
}

void setColour(ScreenQuad& quad, float red, float green, float blue, float alpha) {
  for (ScreenCorner& corner : quad.corners) corner.red = red, corner.green = green, corner.blue = blue, corner.alpha = alpha;
}

}  // namespace kamata::render
