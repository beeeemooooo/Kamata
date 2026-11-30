#pragma once
// What the screen pass's shader reads for one picture (docs/behaviour/render-screen.md 3): the primitives of a `ScreenDraw` in its order, as the records of screen.hlsl's `GpuQuad`, and the runs of one
// blend they fall into. Pure (no graphics API), so that the encoding is tested on the CPU; the pass uploads the records and draws a run at a time.
#include <cstdint>
#include <vector>

#include "core/outcome.h"
#include "render/frontend/screen_draw.h"
#include "render/screen_pass/screen_layout.h"

namespace kamata::render {

// screen.hlsl's `GpuCorner` and `GpuQuad`.
struct GpuScreenCorner {
  float place[4];    // x, y, s, t
  float depth[4];    // q, then unused
  float colour[4];
};
struct GpuScreenQuad {
  GpuScreenCorner corners[4];
  std::uint32_t image;
  std::uint32_t flags;
  std::uint32_t pad[2];
};
static_assert(sizeof(GpuScreenQuad) == 208, "the primitive record is the shader's");

// A run of primitives of one blend: one draw (consecutive primitives that read the picture so far are a run).
struct ScreenRun {
  ScreenBlend blend;
  std::uint32_t first, count;
  bool readsDrawn;   // the primitives read the picture as drawn so far (`kDrawnScreenImage`): they all read the picture as it was before the run (one copy a run: the chip's texture cache is not flushed between them)
};

struct ScreenQuads {
  std::vector<GpuScreenQuad> quads;
  std::vector<ScreenRun> runs;
};

// The records of `draw`. A primitive names image `i` of the pass's `imageCount` images, descriptor entry `SCREEN_SLOT_IMAGE + i`. Fails, saying which, for a draw over the capacity, a primitive that
// names an image there is not, or a texture coordinate whose q is not above zero.
core::Outcome<ScreenQuads> buildScreenQuads(const ScreenDraw& draw, std::uint32_t imageCount);

}  // namespace kamata::render
