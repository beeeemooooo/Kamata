// The ending's pictures and bars over made-up data (src/render/menu/menu_ending_layer.h, docs/status/k8/ending.md 4): a picture's alpha (0, the chip's saturated words), a slot with no texture, its size times the zoom,
// its centre and texture window, and the bars' edges, normal and wide. No byte of the game is in it; the match against the oracle's frames is ending.md 4.
#include <cmath>
#include <cstdio>

#include "render/menu/menu_ending_layer.h"
#include "view/ending_roll.h"

using namespace kamata::render::menu;
using kamata::render::Blend2d;
using kamata::render::TextureId;

namespace {

int g_failures = 0;
#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                               \
    }                                                             \
  } while (0)

bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

}  // namespace

int main() {
  MenuEndingArt art;
  art.slots[1] = {TextureId{42}, 640, 192};

  // Alpha 0, the saturated negative word (FIX 0) and a slot the art lacks: nothing.
  CHECK(!endingPicture(1, 0, 640, 192, 1.0f, art));
  CHECK(!endingPicture(1, 0x80000000u, 640, 192, 1.0f, art));
  CHECK(!endingPicture(2, 0x80, 640, 192, 1.0f, art));

  // Full alpha at zoom 1: the whole width, 192 lines in the middle, added at alpha 1, the window half a texel in.
  const auto full = endingPicture(1, 0x80, 640, 192, 1.0f, art);
  CHECK(full && near(full->x, 0.0f) && near(full->width, 640.0f) && near(full->y, 128.0f) && near(full->height, 192.0f));
  CHECK(full && full->blend == Blend2d::Additive && near(full->colour.alpha, 1.0f) && full->texture == TextureId{42});
  CHECK(full && near(full->u0, 0.5f / 640.0f) && near(full->u1, 640.5f / 640.0f) && near(full->v0, 0.5f / 192.0f));

  // The saturated positive word keeps FIX 0xFF: about twice the picture's colour. A zoom of 1.5 grows it about the centre.
  const auto bright = endingPicture(1, 0x7FFFFFFFu, 640, 192, 1.5f, art);
  CHECK(bright && near(bright->colour.alpha, 255.0f / 128.0f) && near(bright->width, 960.0f) && near(bright->x, -160.0f) && near(bright->y, 80.0f));

  // The bars: solid black to y 44 and from 404, the gradients 44..64 and 384..404; the wide ones 0..128 and 320..448 with 128..148 and 300..320.
  const EndingBars bars = endingBars(false);
  CHECK(bars.quads.size() == 2 && bars.triangles.size() == 4);
  CHECK(near(bars.quads[0].y, 0.0f) && near(bars.quads[0].height, 44.0f) && near(bars.quads[1].y, 404.0f) && near(bars.quads[1].height, 44.0f));
  CHECK(near(bars.triangles[0].y0, 44.0f) && near(bars.triangles[0].y2, 64.0f) && near(bars.triangles[2].y0, 404.0f) && near(bars.triangles[2].y2, 384.0f));
  CHECK(bars.triangles[0].colour0.alpha == 1.0f && bars.triangles[0].colour2.alpha == 0.0f);
  const EndingBars wide = endingBars(true);
  CHECK(near(wide.quads[0].height, 128.0f) && near(wide.quads[1].y, 320.0f) && near(wide.triangles[0].y2, 148.0f) && near(wide.triangles[2].y2, 300.0f));

  // The roll's four line sites (view/ending_roll.h) and nothing else.
  CHECK(kamata::view::ending_roll::isLineSite(0x247608) && kamata::view::ending_roll::isLineSite(0x24765C) && !kamata::view::ending_roll::isLineSite(0x24760C));

  if (g_failures != 0) return 1;
  std::printf("render menu ending: all checks passed\n");
  return 0;
}
