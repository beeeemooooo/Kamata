// The cards' draw list (src/render/frontend/cinematic_card_draw.h, docs/behaviour/cinematic.md 4.7): a strip's quads and the kicks, a sprite's corners and flat colour, the blends, the colour scales of a textured and an untextured primitive,
// the picture a primitive names, and the clip.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "check.h"
#include "render/frontend/cinematic_card_draw.h"

using namespace kamata::render;
namespace view = kamata::view;

namespace {

view::CinematicCardVertex vertex(float x, float y, std::uint8_t r, std::uint8_t a, bool kick = true) {
  view::CinematicCardVertex v;
  v.x = x;
  v.y = y;
  v.colour = {r, r, r, a};
  v.kick = kick;
  return v;
}

view::CinematicFrame frameOf(view::CinematicCardPrimitive p) {
  view::CinematicFrame f;
  f.cardPrimitives.push_back(std::move(p));
  return f;
}

void aStripIsQuadsAndAKickDecidesEachTriangle() {
  view::CinematicCardPrimitive p;
  for (int i = 0; i < 6; ++i) p.vertices.push_back(vertex(10.0f * static_cast<float>(i), static_cast<float>(i % 2), 64, 128));
  p.vertices[5].kick = false;   // the triangle (3, 4, 5) is not drawn: the second quad keeps only (2, 3, 4)
  const auto out = cinematicCardDraw(frameOf(p), {});
  CHECK(out.ok());
  const ScreenDraw& d = out.value;
  CHECK(d.quads.size() == 2 && d.clipTop == kCardClipTop && d.clipBottom == kCardClipBottom);
  CHECK(d.quads[0].corners[0].x == 0.0f && d.quads[0].corners[3].x == 30.0f);   // vertices 0 to 3
  CHECK(d.quads[1].corners[0].x == 20.0f && d.quads[1].corners[2].x == 40.0f && d.quads[1].corners[3].x == 40.0f);   // (2, 3, 4) and a collapsed (3, 4, 4)
  p.vertices[4].kick = false;
  p.vertices[2].kick = false;
  p.vertices[3].kick = false;
  CHECK(cinematicCardDraw(frameOf(p), {}).value.quads.empty());   // no vertex kicks: nothing is drawn
}

void aSpriteIsOneQuadWithTheColourOfItsSecondVertex() {
  view::CinematicCardPrimitive p;
  p.shape = view::CinematicCardShape::Sprite;
  p.blend = view::CinematicCardBlend::Subtractive;
  p.vertices = {vertex(5.0f, 6.0f, 10, 20), vertex(25.0f, 36.0f, 128, 64)};
  const ScreenDraw d = cinematicCardDraw(frameOf(p), {}).value;
  CHECK(d.quads.size() == 1 && d.quads[0].blend == ScreenBlend::Subtract && d.quads[0].image == kNoScreenImage);
  const auto& c = d.quads[0].corners;
  CHECK(c[0].x == 5.0f && c[0].y == 6.0f && c[1].x == 25.0f && c[1].y == 6.0f && c[2].x == 5.0f && c[2].y == 36.0f && c[3].x == 25.0f && c[3].y == 36.0f);
  for (const ScreenCorner& k : c) CHECK(k.red == 128.0f / 255.0f && k.alpha == 0.5f);   // untextured: the pixel's own byte over 255, the alpha over 0x80
}

void aTexturedPrimitiveModulatesAndReadsItsPicture() {
  const std::vector<std::uint8_t> texels(64 * 32 * 4, 255);
  const std::vector<PictureView> pictures = {{16, 16, texels}, {64, 32, texels}};
  view::CinematicCardPrimitive p;
  p.shape = view::CinematicCardShape::Sprite;
  p.blend = view::CinematicCardBlend::Additive;
  p.source = view::CinematicCardSource::Picture;
  p.picture = 1;
  view::CinematicCardVertex a = vertex(0, 0, 176, 128), b = vertex(8, 8, 176, 128);
  a.u = 16.0f, a.v = 8.0f, b.u = 48.0f, b.v = 24.0f;
  p.vertices = {a, b};
  const ScreenDraw d = cinematicCardDraw(frameOf(p), pictures).value;
  CHECK(d.quads.size() == 1 && d.quads[0].image == 1 && d.quads[0].blend == ScreenBlend::Add && d.quads[0].filter == ScreenFilter::Linear && d.quads[0].wrap == ScreenWrap::Clamp);
  CHECK(d.quads[0].corners[0].s == 0.25f && d.quads[0].corners[0].t == 0.25f && d.quads[0].corners[3].s == 0.75f && d.quads[0].corners[3].t == 0.75f);
  CHECK(d.quads[0].corners[0].red == 1.375f);   // 0xB0 over 0x80: the modulation may exceed one
  p.picture = 2;
  CHECK(!cinematicCardDraw(frameOf(p), pictures).ok());   // a picture the set does not hold
}

void theBarsReadThePictureSoFarAndAGradientIgnoresItsAlpha() {
  view::CinematicCardPrimitive bars;
  bars.shape = view::CinematicCardShape::Sprite;
  bars.blend = view::CinematicCardBlend::Normal;
  bars.source = view::CinematicCardSource::PreviousFrame;
  view::CinematicCardVertex a = vertex(0, -2, 176, 48), b = vertex(640, 446, 176, 48);
  a.u = 0.5f, a.v = 0.5f, b.u = 640.5f, b.v = 224.5f;
  bars.vertices = {a, b};
  const ScreenDraw d = cinematicCardDraw(frameOf(bars), {}).value;
  CHECK(d.quads.size() == 1 && d.quads[0].image == kDrawnScreenImage && d.quads[0].blend == ScreenBlend::Over);
  CHECK(d.quads[0].corners[3].s == 640.5f / 640.0f && d.quads[0].corners[3].t == 224.5f / 224.0f);   // texels over the field buffer's 640 x 224
  view::CinematicCardPrimitive gradient;
  gradient.vertices = {vertex(0, 0, 0, 10), vertex(1, 0, 0, 10), vertex(0, 1, 0, 10), vertex(1, 1, 0, 10)};
  const ScreenDraw g = cinematicCardDraw(frameOf(gradient), {}).value;
  CHECK(g.quads.size() == 1 && g.quads[0].blend == ScreenBlend::Over && g.quads[0].corners[0].alpha == 1.0f);   // no alpha blending: the colour as it is
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runCinematicCardDrawUnit() {
  aStripIsQuadsAndAKickDecidesEachTriangle();
  aSpriteIsOneQuadWithTheColourOfItsSecondVertex();
  aTexturedPrimitiveModulatesAndReadsItsPicture();
  theBarsReadThePictureSoFarAndAGradientIgnoresItsAlpha();
  if (g_failures != 0) {
    std::printf("%d checks failed\n", g_failures);
    return 1;
  }
  std::printf("ok\n");
  return 0;
}
