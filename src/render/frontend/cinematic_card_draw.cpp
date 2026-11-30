#include "render/frontend/cinematic_card_draw.h"

#include <string>
#include <utility>

namespace kamata::render {

namespace {

constexpr float kGameOne = 128.0f;     // the chip's 0x80 is 1.0 for an alpha and for the colour that modulates a texel
constexpr float kPixelOne = 255.0f;    // and an untextured colour is the pixel's own byte

ScreenBlend blendOf(view::CinematicCardBlend blend) {
  switch (blend) {
    case view::CinematicCardBlend::Additive: return ScreenBlend::Add;
    case view::CinematicCardBlend::Subtractive: return ScreenBlend::Subtract;
    case view::CinematicCardBlend::Normal:
    case view::CinematicCardBlend::None: break;
  }
  return ScreenBlend::Over;
}

// One corner: the place, the texel as a position in the picture (0 to 1) and the colour; a primitive without alpha blending ignores its alpha. A textured primitive's colour byte modulates the texel with 0x80 as one (the chip's
// MODULATE); an untextured one is the pixel itself, its byte over 255 (the alpha, in either, is over 0x80).
ScreenCorner cornerOf(const view::CinematicCardVertex& v, float width, float height, bool alphaRead, float colourOne) {
  ScreenCorner c;
  c.x = v.x;
  c.y = v.y;
  c.s = v.u / width;
  c.t = v.v / height;
  c.red = static_cast<float>(v.colour[0]) / colourOne;
  c.green = static_cast<float>(v.colour[1]) / colourOne;
  c.blue = static_cast<float>(v.colour[2]) / colourOne;
  c.alpha = alphaRead ? static_cast<float>(v.colour[3]) / kGameOne : 1.0f;
  return c;
}

}  // namespace

core::Outcome<ScreenDraw> cinematicCardDraw(const view::CinematicFrame& frame, std::span<const PictureView> pictures) {
  using Result = core::Outcome<ScreenDraw>;
  ScreenDraw draw;
  draw.clipTop = kCardClipTop;
  draw.clipBottom = kCardClipBottom;
  for (std::size_t n = 0; n < frame.cardPrimitives.size(); ++n) {
    const view::CinematicCardPrimitive& p = frame.cardPrimitives[n];
    ScreenQuad quad;
    quad.blend = blendOf(p.blend);
    quad.filter = ScreenFilter::Linear;
    quad.wrap = ScreenWrap::Clamp;
    float width = 1.0f, height = 1.0f;   // the texels' scale to 0 to 1
    if (p.source == view::CinematicCardSource::Picture) {
      if (p.picture >= pictures.size() || pictures[p.picture].width == 0) return Result::failure("card primitive " + std::to_string(n) + " names picture " + std::to_string(p.picture) + " of " + std::to_string(pictures.size()));
      quad.image = p.picture;
      width = static_cast<float>(pictures[p.picture].width);
      height = static_cast<float>(pictures[p.picture].height);
    } else if (p.source == view::CinematicCardSource::PreviousFrame) {
      quad.image = kDrawnScreenImage;
      width = kCardBufferWidth;
      height = kCardBufferHeight;
    }
    const bool alphaRead = p.blend != view::CinematicCardBlend::None;
    const float colourOne = p.source == view::CinematicCardSource::None ? kPixelOne : kGameOne;
    const auto corner = [&](std::size_t i) { return cornerOf(p.vertices[i], width, height, alphaRead, colourOne); };
    if (p.shape == view::CinematicCardShape::Sprite) {
      if (p.vertices.size() < 2) return Result::failure("card primitive " + std::to_string(n) + " is a sprite of " + std::to_string(p.vertices.size()) + " vertices");
      const ScreenCorner a = corner(0), b = corner(1);
      const auto flat = [&](ScreenCorner c) { c.red = b.red, c.green = b.green, c.blue = b.blue, c.alpha = b.alpha; return c; };   // the sprite's colour is its second vertex's
      ScreenCorner topRight = a, bottomLeft = a, bottomRight = b;
      topRight.x = b.x, topRight.s = b.s;
      bottomLeft.y = b.y, bottomLeft.t = b.t;
      quad.corners = {flat(a), flat(topRight), flat(bottomLeft), flat(bottomRight)};
      draw.quads.push_back(quad);
      continue;
    }
    // A strip: the triangle (i-2, i-1, i) is drawn when vertex i kicks. The quad of vertices k to k + 3 holds the triangles of k + 2 and k + 3.
    const std::size_t count = p.vertices.size();
    for (std::size_t k = 0; k + 2 < count; k += 2) {
      const bool first = p.vertices[k + 2].kick;
      const bool second = k + 3 < count && p.vertices[k + 3].kick;
      if (!first && !second) continue;
      ScreenCorner c0 = corner(k), c1 = corner(k + 1), c2 = corner(k + 2), c3 = k + 3 < count ? corner(k + 3) : c2;
      if (!second) c3 = c2;                      // the second triangle (k + 1, k + 2, k + 3) collapses
      if (!first) c0 = c1;                       // the first triangle (k, k + 1, k + 2) collapses
      quad.corners = {c0, c1, c2, c3};
      draw.quads.push_back(quad);
    }
  }
  return Result::success(std::move(draw));
}

}  // namespace kamata::render
