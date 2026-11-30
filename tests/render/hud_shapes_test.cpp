// The HUD's flat shapes (src/render/hud/hud_shapes.h, docs/behaviour/hud-state.md 3): the frames, rule panels, lines and position box as quads. The numbers are the measured ones of Fukami's
// frame t-4806 (at the screen's 640 columns): the label bracket's bar is 13 rows and its rule the 14th and 15th, a lap row's bar 15 rows and its rule rows 16 and 17.
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "render/hud/hud_shapes.h"

using namespace kamata::render;
using namespace kamata::render::hud;

namespace {

bool covers(const Quad2d& q, float x, float y) { return x >= q.x && x < q.x + q.width && y >= q.y && y < q.y + q.height; }

void theLabelBracketIsTwoBarsABandAndARule() {
  Layer2d layer;
  appendFrame(layer, draw::Frame{454, 78});
  CHECK(layer.quads.size() == 4);
  if (layer.quads.size() != 4) return;
  const auto& q = layer.quads;
  // The rule is drawn first (the original draws the line, then the polygon): grey, 103 wide, rows 91 and 92.
  CHECK(q[0].x == 454.0f && q[0].width == 103.0f && q[0].y == 91.0f && q[0].height == 2.0f);
  CHECK(q[0].colour.red == 112.0f / 255.0f && q[0].colour.green == q[0].colour.red && q[0].colour.alpha == 1.0f);
  // The left bar: three columns, 13 rows, red (240, 0, 0); the right bar at +100; the band between them black at alpha 0x4C of 0x80.
  CHECK(q[1].x == 454.0f && q[1].width == 3.0f && q[1].y == 78.0f && q[1].height == 13.0f);
  CHECK(q[1].colour.red == 240.0f / 255.0f && q[1].colour.green == 0.0f && q[1].colour.blue == 0.0f);
  CHECK(q[3].x == 554.0f && q[3].width == 3.0f && q[3].height == 13.0f);
  CHECK(q[2].x == 457.0f && q[2].width == 97.0f && q[2].colour.red == 0.0f && q[2].colour.alpha == 76.0f / 128.0f);
  for (const Quad2d& quad : q) CHECK(quad.texture == kNoTexture && quad.blend == Blend2d::Alpha);
}

void aLapRowIsABarABandAndARule() {
  Layer2d layer;
  appendLine(layer, draw::Line{464, 97});
  CHECK(layer.quads.size() == 3);
  if (layer.quads.size() != 3) return;
  const auto& q = layer.quads;
  CHECK(q[0].y == 112.0f && q[0].height == 2.0f && q[0].width == 190.0f);   // rule rows 112 and 113
  CHECK(q[1].x == 464.0f && q[1].y == 97.0f && q[1].width == 3.0f && q[1].height == 15.0f);   // bar rows 97 to 111
  CHECK(q[2].x == 467.0f && q[2].width == 187.0f && q[2].colour.alpha == 76.0f / 128.0f);
}

void theRuleUnderTheLapRecordIsTheTableColourAndTheBandIsCutAtTheCorner() {
  Layer2d layer;
  appendRows(layer, draw::Rows{0, 96});
  CHECK(layer.quads.size() == 3 && layer.triangles.size() == 1);   // the rule, the band, the rectangle below the cut, and the triangle of the cut corner
  if (layer.quads.size() != 3 || layer.triangles.size() != 1) return;
  const auto& q = layer.quads;
  CHECK(q[0].y == 110.0f && q[0].height == 2.0f && q[0].width == 170.0f);   // the rule first (the layer is drawn last to first: it ends on top of the band): rows 110 and 111 (measured)
  CHECK(q[0].colour.red > q[0].colour.green && q[0].colour.green > q[0].colour.blue);   // a designed red (ours)
  CHECK(q[1].x == 0.0f && q[1].y == 96.0f && q[1].width == 158.0f && q[1].height == 31.0f);
  CHECK(q[2].x == 158.0f && q[2].y == 112.0f && q[2].x + q[2].width == 170.0f && q[2].y + q[2].height == 127.0f);   // the part of the band under the cut, down to where the band ends
  // The polygon's slanted edge from (158, 96) to (170, 112), down to the rule's first row (110): the triangle stops above the rule, which the layer draws over quads and not over triangles.
  const Triangle2d& t = layer.triangles[0];
  CHECK(t.x0 == 158.0f && t.y0 == 96.0f && t.x1 == 168.5f && t.y1 == 110.0f && t.x2 == 158.0f && t.y2 == 110.0f);
  CHECK(t.colour0.alpha == 76.0f / 128.0f && t.colour1.alpha == t.colour0.alpha && t.colour2.alpha == t.colour0.alpha);
}

void thePositionBandRunsToTheEdgeOfTheScreen() {
  Layer2d layer;
  appendBox(layer, draw::Box{0});
  CHECK(layer.quads.size() == 1 && layer.triangles.size() == 1);
  if (layer.quads.size() != 1 || layer.triangles.size() != 1) return;
  const auto& q = layer.quads[0];
  CHECK(q.x == 466.0f && q.x + q.width == 640.0f && q.y == 3.0f && q.height == 16.0f);
  // The slanted left side, 8 to the left over 16 rows: (466, 3), (458, 19), (466, 19).
  const Triangle2d& t = layer.triangles[0];
  CHECK(t.x0 == 466.0f && t.y0 == 3.0f && t.x1 == 458.0f && t.y1 == 19.0f && t.x2 == 466.0f && t.y2 == 19.0f);
}

}  // namespace

// The two-player race's variants (`0x252E50` and `0x253410` in race mode 6): the rows panel runs to the left of its x (a mirror of the one-player panel about x), the position band is at the left edge, 174
// wide with its slant on the right, `player * 0xE0` rows down.
void theTwoPlayerShapesAreMirrored() {
  Layer2d normal, mirrored;
  appendRows(normal, draw::Rows{100, 20});
  appendRows(mirrored, draw::Rows{100, 20}, true);
  CHECK(normal.quads.size() == mirrored.quads.size() && normal.triangles.size() == 1 && mirrored.triangles.size() == 1);
  for (std::size_t i = 0; i < normal.quads.size() && i < mirrored.quads.size(); ++i) {
    CHECK(mirrored.quads[i].y == normal.quads[i].y && mirrored.quads[i].width == normal.quads[i].width);
    CHECK(mirrored.quads[i].x + mirrored.quads[i].width - 100.0f == 100.0f - normal.quads[i].x);   // the reflection about x = 100
  }
  CHECK(mirrored.triangles[0].x0 == 100.0f - (normal.triangles[0].x0 - 100.0f) && mirrored.triangles[0].x1 == 100.0f - (normal.triangles[0].x1 - 100.0f));
  Layer2d box;
  appendBox(box, draw::Box{1}, true);
  CHECK(box.quads.size() == 1 && box.quads[0].x == 0.0f && box.quads[0].width == 174.0f && box.quads[0].y == 3.0f + 224.0f && box.quads[0].height == 16.0f);
  CHECK(box.triangles.size() == 1 && box.triangles[0].x0 == 174.0f && box.triangles[0].x1 == 182.0f && box.triangles[0].y1 == 19.0f + 224.0f);
  Layer2d one;
  appendBox(one, draw::Box{1});   // one player's race does not read the player
  CHECK(one.quads[0].y == 3.0f && one.quads[0].x == 466.0f);
}

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runHudShapesUnit() {
  theTwoPlayerShapesAreMirrored();
  theLabelBracketIsTwoBarsABandAndARule();
  aLapRowIsABarABandAndARule();
  theRuleUnderTheLapRecordIsTheTableColourAndTheBandIsCutAtTheCorner();
  thePositionBandRunsToTheEdgeOfTheScreen();
  if (g_failures != 0) {
    std::printf("hud_shapes_unit: %d failures\n", g_failures);
    return 1;
  }
  std::printf("hud_shapes_unit: ok\n");
  return 0;
}
