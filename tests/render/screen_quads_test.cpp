// The screen pass's encoding (src/render/screen_pass/detail/screen_quads.h) on the CPU: a `ScreenDraw`'s primitives become the shader's records in order, consecutive primitives of one blend are one
// run, an image index becomes the descriptor entry after the pass's picture, the filter, the wrap and the multiplying blend ride in the flags, and a draw the pass cannot take is refused.
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "render/screen_pass/detail/screen_quads.h"

using namespace kamata::render;

int g_failures = 0;

int main() {
  ScreenDraw draw;
  draw.quads.push_back(screenFill(0.0f, 0.0f, 640.0f, 448.0f, 0.0f, 0.0f, 0.0f, 0.5f));
  ScreenQuad textured = screenFill(10.0f, 20.0f, 30.0f, 40.0f, 1.0f, 0.5f, 0.25f, 1.0f);
  textured.image = 1;
  textured.corners[3].s = 1.0f, textured.corners[3].t = 2.0f, textured.corners[3].q = 0.5f;
  draw.quads.push_back(textured);
  ScreenQuad glow = textured;
  glow.blend = ScreenBlend::Add;
  glow.filter = ScreenFilter::Point;
  draw.quads.push_back(glow);
  draw.quads.push_back(glow);
  ScreenQuad grid = textured;
  grid.blend = ScreenBlend::Multiply;
  grid.wrap = ScreenWrap::Repeat;
  draw.quads.push_back(grid);

  const auto quads = buildScreenQuads(draw, 2);
  CHECK(quads.ok());
  if (quads.ok()) {
    const ScreenQuads& out = quads.value;
    CHECK(out.quads.size() == 5 && out.runs.size() == 3);
    CHECK(out.runs[0].blend == ScreenBlend::Over && out.runs[0].first == 0 && out.runs[0].count == 2);
    CHECK(out.runs[1].blend == ScreenBlend::Add && out.runs[1].first == 2 && out.runs[1].count == 2);
    CHECK(out.runs[2].blend == ScreenBlend::Multiply && out.runs[2].first == 4 && out.runs[2].count == 1);
    CHECK(out.quads[0].image == SCREEN_NO_IMAGE && out.quads[0].flags == SCREEN_FLAG_LINEAR);
    CHECK(out.quads[1].image == SCREEN_SLOT_IMAGE + 1 && out.quads[1].flags == SCREEN_FLAG_LINEAR);
    CHECK(out.quads[2].flags == 0u && out.quads[4].flags == (SCREEN_FLAG_LINEAR | SCREEN_FLAG_REPEAT | SCREEN_FLAG_MULTIPLY));
    const GpuScreenCorner& last = out.quads[1].corners[3];
    CHECK(last.place[0] == 30.0f && last.place[1] == 40.0f && last.place[2] == 1.0f && last.place[3] == 2.0f && last.depth[0] == 0.5f);
    CHECK(last.colour[0] == 1.0f && last.colour[1] == 0.5f && last.colour[2] == 0.25f && last.colour[3] == 1.0f);
    CHECK(out.quads[0].corners[1].place[0] == 640.0f && out.quads[0].corners[2].place[1] == 448.0f && out.quads[0].corners[0].colour[3] == 0.5f);
  }

  ScreenDraw feedback;   // the picture the pass drew before is an image of no number, and the subtracting blend a run of its own
  ScreenQuad again = textured;
  again.image = kDrawnScreenImage;
  feedback.quads.push_back(again);
  ScreenQuad fade = screenFill(0.0f, 0.0f, 10.0f, 10.0f, 1.0f, 1.0f, 1.0f, 0.25f, ScreenBlend::Subtract);
  feedback.quads.push_back(fade);
  const auto fed = buildScreenQuads(feedback, 0);
  CHECK(fed.ok() && fed.value.quads[0].image == SCREEN_SLOT_DRAWN && fed.value.runs.size() == 2 && fed.value.runs[0].readsDrawn && fed.value.runs[1].blend == ScreenBlend::Subtract && !fed.value.runs[1].readsDrawn);
  feedback.quads.push_back(again);
  feedback.quads.push_back(again);
  const auto twice = buildScreenQuads(feedback, 0);
  CHECK(twice.ok() && twice.value.runs.size() == 3 && twice.value.runs[2].readsDrawn && twice.value.runs[2].count == 2);   // two readers in a row are one run: both read the picture as it was before the run
  feedback.quads.resize(2);
  ScreenDraw clipped = feedback;
  CHECK(hashScreenDraw(clipped) == hashScreenDraw(feedback));
  clipped.clipTop = 46.0f;
  clipped.clipBottom = 408.0f;
  CHECK(hashScreenDraw(clipped) != hashScreenDraw(feedback));   // a clip is part of the value; the default is not hashed

  CHECK(!buildScreenQuads(draw, 1).ok());   // the textured primitives name image 1 of one
  ScreenDraw flat;
  flat.quads.push_back(textured);
  flat.quads[0].corners[2].q = 0.0f;
  CHECK(!buildScreenQuads(flat, 2).ok());
  ScreenDraw full;
  full.quads.assign(kMaxScreenQuads + 1, screenFill(0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f));
  CHECK(!buildScreenQuads(full, 0).ok());
  full.quads.pop_back();
  CHECK(buildScreenQuads(full, 0).ok());
  CHECK(buildScreenQuads(ScreenDraw{}, 0).ok() && buildScreenQuads(ScreenDraw{}, 0).value.runs.empty());

  if (g_failures == 0) std::printf("screen_quads_unit: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
