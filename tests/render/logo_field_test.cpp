// The logo pass's encoding of a field (src/render/logo_pass/plan/logo_field.h): the primitives in the game's order, the runs of one blend, a point's pixel and fog, the triangle's third corner and the refusals. What each check protects is stated at it.
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "render/logo_pass/plan/logo_field.h"

using namespace kamata::render;

namespace {

LogoDraw sample() {
  LogoDraw draw;
  LogoTriangle t;
  t.x0 = 10, t.y0 = 20, t.x1 = 30, t.y1 = 40, t.x2 = 50, t.y2 = 60;
  t.colour = {200, 0, 0, 2};
  draw.triangles.push_back(t);
  LogoSprite over;
  over.image = 1;
  over.x0 = 1, over.y0 = 2, over.x1 = 3, over.y1 = 4;
  over.u0 = 0.25f, over.v1 = 0.75f;
  over.colour = {0x80, 0x40, 0x20, 0x40};
  draw.sprites.push_back(over);
  LogoSprite added = over;
  added.additive = true;
  draw.sprites.push_back(added);
  LogoPoint p;
  p.x = 100.75f, p.y = 50.5f;
  p.colour = {255, 0, 0, 0x80};
  p.fog = 51;   // a fifth
  draw.points.push_back(p);
  draw.shade = 0.5f;
  draw.feedbackAlpha = 0x20;
  return draw;
}

void order() {
  const auto built = buildLogoField(sample(), 2);
  CHECK(built.ok());
  const LogoField& field = built.value;
  // The game's order after the model's environment list: the sprites (over, then added), the point and the shade (over), then the streak's triangle (added); a run is a draw of one blend. The glow is not
  // among them (the draw's feedback alpha is the glow's, which the pass draws between the model's two lists).
  CHECK(field.prims.size() == 2 + 1 + 1 + 1);
  CHECK(field.runs.size() == 4);
  CHECK(field.runs[0].mix == Mix::Over && field.runs[0].first == 0 && field.runs[0].count == 1);
  CHECK(field.runs[1].mix == Mix::Add && field.runs[1].first == 1 && field.runs[1].count == 1);
  CHECK(field.runs[2].mix == Mix::Over && field.runs[2].first == 2 && field.runs[2].count == 2);
  CHECK(field.runs[3].mix == Mix::Add && field.runs[3].first == 4 && field.runs[3].count == 1);
}

void primitives() {
  const LogoField field = buildLogoField(sample(), 2).value;
  // A triangle: its third corner rides in the first two texture coordinates; the colour is the dot's bytes over 255, the alpha over 0x80.
  const GpuPrim& t = field.prims[4];
  CHECK(t.kind == LOGO_KIND_TRIANGLE && t.p0[0] == 10 && t.p1[1] == 40 && t.uv[0] == 50 && t.uv[1] == 60 && t.image == LOGO_NO_IMAGE);
  CHECK(std::fabs(t.colour[0] - 200.0f / 255.0f) < 1e-6f && t.colour[3] == 2.0f / 128.0f);
  // A sprite: the picture's entry, the texture coordinates, and a colour that is modulated (0x80 is one).
  const GpuPrim& s = field.prims[0];
  CHECK(s.kind == LOGO_KIND_RECT && s.image == LOGO_SLOT_IMAGE + 1 && s.uv[0] == 0.25f && s.uv[3] == 0.75f && s.colour[0] == 1.0f && s.colour[1] == 0.5f && s.colour[3] == 0.5f);
  // A point is the pixel that holds its place, with the fog pulling the colour towards black.
  const GpuPrim& p = field.prims[2];
  CHECK(p.kind == LOGO_KIND_RECT && p.p0[0] == 100.0f && p.p0[1] == 50.0f && p.p1[0] == 101.0f && p.p1[1] == 51.0f && std::fabs(p.colour[0] - 0.2f) < 1e-6f && p.colour[3] == 1.0f);
  // The shade is black over the whole field.
  const GpuPrim& shade = field.prims[3];
  CHECK(shade.p1[0] == kLogoWidth && shade.p1[1] == kLogoHeight && shade.colour[0] == 0.0f && shade.colour[3] == 0.5f);
}

void emptyAndRefusals() {
  const auto none = buildLogoField(LogoDraw{}, 0);
  CHECK(none.ok() && none.value.prims.empty() && none.value.runs.empty());
  LogoDraw bad;
  LogoSprite sprite;
  sprite.image = 2;
  bad.sprites.push_back(sprite);
  CHECK(!buildLogoField(bad, 2).ok());   // two images: 0 and 1
  LogoDraw tooMany;
  tooMany.points.resize(kMaxLogoPoints + 1);
  CHECK(!buildLogoField(tooMany, 0).ok());
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runLogoFieldUnit() {
  order();
  primitives();
  emptyAndRefusals();
  if (g_failures != 0) {
    std::printf("logo_field_unit: %d checks failed\n", g_failures);
    return 1;
  }
  std::printf("logo_field_unit: ok\n");
  return 0;
}
