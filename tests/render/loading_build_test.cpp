// The loading screen's draw list (src/render/frontend/loading_build.h, loading_pictures.h) on the CPU, over a made-up picture (no byte of the game is in it): what protects the reading of the game's draw calls.
// The set-up tick is an empty list (black); each piece of a layer drawn is one added primitive of image 0 with the layer's alpha over the chip's 0x80, in the game's order, its texels moved half a pixel as the
// title's sprites are; a layer of alpha 0 draws nothing (the chip's alpha test); the hash follows every field; the pictures hold the one image as RGBA8.
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "render/frontend/loading_build.h"
#include "render/frontend/loading_pictures.h"
#include "render/frontend/screen_draw.h"

using namespace kamata;
using namespace kamata::render;

namespace {

bool near(float a, float b, float tolerance = 1e-5f) { return std::fabs(a - b) <= tolerance; }

view::LoadingPiece piece(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1) {
  view::LoadingPiece p;
  p.x0 = x0, p.y0 = y0, p.x1 = x1, p.y1 = y1, p.u0 = u0, p.v0 = v0, p.u1 = u1, p.v1 = v1;
  return p;
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runLoadingBuildUnit() {
  // Nothing drawn (the race's set-up tick): the picture is black, so the list is empty.
  view::LoadingFrame blank;
  const auto none = buildLoadingDraw(blank, 496.0f, 32.0f);
  CHECK(none.ok() && none.value.quads.empty());

  // Two layers: the first with two pieces at alpha 64, the second with one at alpha 0 (skipped), the third at 0x80.
  view::LoadingFrame frame;
  frame.drawn = true;
  frame.layers.push_back({64, {piece(100.0f, 200.0f, 130.0f, 216.0f, 0.0f, 2.0f, 30.0f, 4.0f), piece(300.0f, 200.0f, 330.0f, 216.0f, 4.0f, 2.0f, 34.0f, 4.0f)}});
  frame.layers.push_back({0, {piece(10.0f, 10.0f, 20.0f, 20.0f, 0.0f, 0.0f, 1.0f, 1.0f)}});
  frame.layers.push_back({128, {piece(500.0f, 100.0f, 520.0f, 110.0f, 8.0f, 8.0f, 9.0f, 9.0f)}});
  const auto built = buildLoadingDraw(frame, 496.0f, 32.0f);
  CHECK(built.ok());
  if (!built.ok()) return 1;
  const ScreenDraw& draw = built.value;
  CHECK(draw.quads.size() == 3);
  for (const ScreenQuad& quad : draw.quads) CHECK(quad.image == kLoadingImage && quad.blend == ScreenBlend::Add && quad.filter == ScreenFilter::Linear && quad.wrap == ScreenWrap::Clamp);
  CHECK(near(draw.quads[0].corners[0].red, 1.0f) && near(draw.quads[0].corners[3].blue, 1.0f) && near(draw.quads[0].corners[2].alpha, 0.5f) && near(draw.quads[2].corners[1].alpha, 1.0f));
  // The first piece: 30 pixels for 30 texels across (a texel a pixel), 16 rows for 2 texels down (an eighth of a texel a row); the texels are moved half a pixel back, then normalised by the picture's size.
  const ScreenQuad& first = draw.quads[0];
  CHECK(near(first.corners[0].x, 100.0f) && near(first.corners[1].x, 130.0f) && near(first.corners[0].y, 200.0f) && near(first.corners[2].y, 216.0f));
  CHECK(near(first.corners[0].s, -0.5f / 496.0f) && near(first.corners[1].s, 29.5f / 496.0f));
  CHECK(near(first.corners[0].t, (2.0f - 0.5f * 0.125f) / 32.0f) && near(first.corners[2].t, (4.0f - 0.5f * 0.125f) / 32.0f));
  CHECK(near(draw.quads[1].corners[0].x, 300.0f) && near(draw.quads[1].corners[0].s, 3.5f / 496.0f));   // the second piece of the layer, in the game's order

  // The hash follows every field and the version.
  CHECK(hashScreenDraw(draw) == hashScreenDraw(built.value) && hashScreenDraw(ScreenDraw{}) != hashScreenDraw(draw));
  view::LoadingFrame dimmer = frame;
  dimmer.layers[0].alpha = 63;
  CHECK(hashScreenDraw(buildLoadingDraw(dimmer, 496.0f, 32.0f).value) != hashScreenDraw(draw));

  // The pictures hold the one image: the run's picture as RGBA8, white and the palette's alpha (the game's 0x80 is one).
  assets::LoadingArt art;
  art.picture.texture.width = 4, art.picture.texture.height = 2, art.picture.texture.indexed = true;
  art.picture.texture.indices = {0, 1, 2, 3, 3, 2, 1, 0};
  art.picture.texture.palette[0] = 0x00FFFFFFu, art.picture.texture.palette[1] = 0x20FFFFFFu, art.picture.texture.palette[2] = 0x40FFFFFFu, art.picture.texture.palette[3] = 0x80FFFFFFu;
  const auto pictures = LoadingPictures::make(art);
  CHECK(pictures->images().size() == 1 && pictures->images()[0].width == 4 && pictures->images()[0].height == 2 && pictures->images()[0].rgba.size() == 32);
  CHECK(pictures->images()[0].rgba[0] == 255 && pictures->images()[0].rgba[3] == 0 && pictures->images()[0].rgba[15] == 255 && pictures->images()[0].rgba[7] < pictures->images()[0].rgba[11]);
  const auto drawn = pictures->draw(frame);   // through the pictures, as the program does: the size of the image is the picture's own (4 x 2)
  CHECK(drawn.ok() && drawn.value.quads.size() == 3 && near(drawn.value.quads[0].corners[1].s, 29.5f / 4.0f));

  if (g_failures == 0) std::printf("loading_build_unit: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
