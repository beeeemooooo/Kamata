// The cinematic's 2D layer (src/render/frontend/cinematic_layer.h, docs/behaviour/cinematic.md 3.1 and 4): the bars and flash, the banner at its place with its alpha, the flare's quadrants, the particles' lines and the layer's capacity.
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "render/frontend/cinematic_layer.h"
#include "render/frontend/projection.h"
#include "render/frontend/screen_fill.h"

using namespace kamata::render;
namespace view = kamata::view;

namespace {

CinematicLayerPictures pictures() {
  CinematicLayerPictures p;
  p.banner = TextureId{static_cast<std::uint32_t>(kFirstHudTexture)};
  p.pictures.push_back(TextureId{static_cast<std::uint32_t>(kFirstHudTexture) + 1u});
  return p;
}

void aTickWithNothingIsEmpty() {
  const Layer2d layer = cinematicLayer(view::CinematicFrame{}, 4.0f / 3.0f, pictures());
  CHECK(layer.quads.empty() && layer.triangles.empty());
}

void theBannerIsAtItsPlaceWithItsAlpha() {
  view::CinematicFrame frame;
  frame.bannerAlpha = 64;
  const Layer2d layer = cinematicLayer(frame, 4.0f / 3.0f, pictures());
  CHECK(layer.quads.size() == 1);
  const Quad2d& q = layer.quads[0];
  CHECK(q.x == 152.0f && q.y == 196.0f && q.width == 512.0f && q.height == 56.0f);
  CHECK(q.colour.alpha == 0.5f && q.blend == Blend2d::Alpha && q.texture == pictures().banner);
  frame.bannerAlpha = 0;
  CHECK(cinematicLayer(frame, 4.0f / 3.0f, pictures()).quads.empty());
}

void aFlarePictureIsFourQuadrantsFromTheCentre() {
  view::CinematicFrame frame;
  view::CinematicFlareSprite sprite;
  sprite.x = 300.0f;
  sprite.y = 200.0f;
  sprite.halfWidth = 20.0f;
  sprite.halfHeight = 10.0f;
  sprite.colour = {128, 64, 0};
  sprite.strength = 32;
  sprite.picture = 0;
  frame.flare.push_back(sprite);
  const Layer2d layer = cinematicLayer(frame, 4.0f / 3.0f, pictures());
  CHECK(layer.quads.size() == 4);
  for (const Quad2d& q : layer.quads) {
    CHECK(q.x == 300.0f && q.y == 200.0f && (q.width == 20.0f || q.width == -20.0f) && (q.height == 10.0f || q.height == -10.0f));
    CHECK(q.u0 == 1016.0f / 1024.0f && q.u1 == 8.0f / 1024.0f && q.blend == Blend2d::Additive);
    CHECK(q.colour.red == 1.0f && q.colour.green == 0.5f && q.colour.alpha == 0.25f);
  }
  frame.flare[0].picture = 1;   // a picture the layer does not hold: nothing is drawn
  CHECK(cinematicLayer(frame, 4.0f / 3.0f, pictures()).quads.empty());
}

// Shot 37's rings: each ring's particles' four steps in order, a quad each from the step's two corners over texels 0.5 to 15.5 of the 16 by 16 picture, the ring's colour and alpha, added. The flash is not here: it is in the picture the grade takes (`ColourGradeFacts::flashMix`).
void theRingsAreFourSpritesAParticle() {
  view::CinematicFrame frame;
  frame.ringPicture = 0;
  frame.ringFlashAlpha = 100;
  view::CinematicRing ring;
  ring.alpha = 64;
  ring.colour = {128, 64, 0};
  ring.particles[0].steps[2] = {10.0f, 20.0f, 30.0f, 50.0f};
  frame.rings.push_back(ring);
  CHECK(cinematicLayer(frame, 4.0f / 3.0f, pictures()).quads.empty());   // not over the bars and the flash: they are in the pre-grade layer
  const Layer2d layer = cinematicPreGradeLayer(frame, 4.0f / 3.0f, pictures());
  CHECK(layer.quads.size() == 4 * 32);   // the sprites alone
  const Quad2d& q = layer.quads[2];
  CHECK(q.x == 10.0f && q.y == 20.0f && q.width == 20.0f && q.height == 30.0f && q.blend == Blend2d::Additive && q.texture == pictures().pictures[0]);
  CHECK(q.u0 == 0.5f / 16.0f && q.v1 == 15.5f / 16.0f && q.colour.red == 1.0f && q.colour.green == 0.5f && q.colour.alpha == 0.5f);
  frame.ringPicture = 7;   // a picture the layer does not hold: no sprite is drawn
  CHECK(cinematicPreGradeLayer(frame, 4.0f / 3.0f, pictures()).quads.empty());
}

// The particles of shots 13 and 36 are the scene's sparks (depth tested against the cars: `FrameInputs::cinematicParticles`), so the 2D layer holds none of them, however many there are.
void theParticlesAreNotInTheLayer() {
  view::CinematicFrame frame;
  view::CinematicParticle particle;
  for (std::size_t i = 0; i < particle.vertices.size(); ++i) {
    particle.vertices[i].x = 10.0f * static_cast<float>(i);
    particle.vertices[i].y = 5.0f;
    particle.vertices[i].colour = {128, 128, 128, static_cast<std::uint8_t>(i % 2 == 0 ? 128 : 0)};
  }
  frame.particles.push_back(particle);
  CHECK(cinematicLayer(frame, 4.0f / 3.0f, pictures()).triangles.empty());
  frame.particles.assign(kMaxTriangles2d / 6 + 10, view::CinematicParticle{});
  const Layer2d layer = cinematicLayer(frame, 4.0f / 3.0f, pictures());
  CHECK(withinCapacity(layer) && layer.triangles.empty());
}

bool near(float a, float b) { return a - b < 1e-3f && b - a < 1e-3f; }

// The fill of the band between the bars (lines 46 to 406, screen_fill.h): none at or under 4:3 (the oracle's 597 x 448 too), the whole band's height from an output as wide as the band, and a ramp between.
void theFillGrowsFrom4By3ToTheBand() {
  CHECK(letterboxFill(4.0f / 3.0f, 46.0f, 406.0f) == ScreenFill{});
  CHECK(letterboxFill(597.0f / 448.0f, 46.0f, 406.0f) == ScreenFill{});
  CHECK(letterboxFill(1.0f, 46.0f, 406.0f) == ScreenFill{});
  const ScreenFill wide = letterboxFill(16.0f / 9.0f, 46.0f, 406.0f);
  CHECK(near(wide.zoom, 448.0f / 360.0f) && near(wide.centreLine, 226.0f));
  CHECK(letterboxFill(32.0f / 9.0f, 46.0f, 406.0f) == wide);   // past the band's width the zoom stays: the projection shows more at the sides
  const ScreenFill between = letterboxFill(1.5f, 46.0f, 406.0f);   // zoom 1.125: of the way to the band's 448 / 360
  CHECK(near(between.zoom, 1.125f) && near(between.centreLine, 224.0f + 2.0f * (0.125f / (448.0f / 360.0f - 1.0f))));
}

// On a layer wider than 640 the game's columns are in the middle, as the 3D picture's horizontal-plus projection has them (the banner was left of the middle before playtest 1.2).
void aWideLayerCentresTheGamesScreen() {
  view::CinematicFrame frame;
  frame.bannerAlpha = 64;
  const Layer2d layer = cinematicLayer(frame, 16.0f / 9.0f, pictures());
  const float margin = (layer.width - 640.0f) * 0.5f;
  CHECK(near(layer.width, 480.0f * 16.0f / 9.0f) && layer.quads.size() == 1 && near(layer.quads[0].x, 152.0f + margin) && near(layer.quads[0].y, 196.0f) && near(layer.quads[0].width, 512.0f));
}

// Filled at 16:9: the banner enlarged about the middle column and line 226, the bars pushed to the layer's edges (the top bar ends at line 0 of the output, the bottom one starts at 448).
void aFilledLayerEnlargesAboutTheBand() {
  view::CinematicFrame frame;
  frame.bannerAlpha = 64;
  frame.letterbox = true;
  const ScreenFill fill = letterboxFill(16.0f / 9.0f, 46.0f, 406.0f);
  const Layer2d layer = cinematicLayer(frame, 16.0f / 9.0f, pictures(), fill);
  CHECK(layer.quads.size() == 3);
  if (layer.quads.size() != 3) return;
  const Quad2d &top = layer.quads[0], &bottom = layer.quads[1], &banner = layer.quads[2];
  CHECK(near(top.y + top.height, 0.0f) && near(bottom.y, 448.0f) && near(top.width, layer.width) && top.x == 0.0f);
  CHECK(near(banner.x, layer.width * 0.5f + (152.0f - 320.0f) * fill.zoom) && near(banner.y, 224.0f + (196.0f - 226.0f) * fill.zoom) && near(banner.width, 512.0f * fill.zoom) && near(banner.height, 56.0f * fill.zoom));
}

// The 3D picture's enlargement in the clip (projection.h): the band's edge lines reach the output's edges, its centre line the middle; none is the identity.
void theClipEnlargementPutsTheBandOnTheOutput() {
  const ScreenFill fill = letterboxFill(16.0f / 9.0f, 46.0f, 406.0f);
  const kamata::core::Mat4 m = fillMatrix(fill);
  const auto yOf = [&](float line) {   // a clip point at w = 2 on the line, through the matrix, divided by w
    const float y = (1.0f - 2.0f * line / 448.0f) * 2.0f;
    return (y * m.row[1].y + 2.0f * m.row[3].y) / 2.0f;
  };
  CHECK(near(yOf(46.0f), 1.0f) && near(yOf(406.0f), -1.0f) && near(yOf(226.0f), 0.0f) && near(m.row[0].x, fill.zoom));
  const kamata::core::Mat4 none = fillMatrix(ScreenFill{});
  CHECK(none.row[0].x == 1.0f && none.row[1].y == 1.0f && none.row[3].y == 0.0f);
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runCinematicLayerUnit() {
  theFillGrowsFrom4By3ToTheBand();
  aWideLayerCentresTheGamesScreen();
  aFilledLayerEnlargesAboutTheBand();
  theClipEnlargementPutsTheBandOnTheOutput();
  aTickWithNothingIsEmpty();
  theBannerIsAtItsPlaceWithItsAlpha();
  aFlarePictureIsFourQuadrantsFromTheCentre();
  theRingsAreFourSpritesAParticle();
  theParticlesAreNotInTheLayer();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("cinematic layer: ok\n");
  return 0;
}
