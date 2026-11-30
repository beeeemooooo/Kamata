#pragma once
// What the logo pass's shader reads for one field (docs/behaviour/render-logo.md 2): the primitives of a `LogoDraw` that follow the model's environment list (the glow is not one: logo_glow.h), in the game's order, as the records of logo.hlsl's `GpuPrim`, and the runs of one blend
// they fall into. Pure (no graphics API), so that the encoding is tested on the CPU; the pass uploads the records and draws a run at a time.
#include <cstdint>
#include <vector>

#include "core/outcome.h"
#include "render/frontend/logo_draw.h"
#include "render/logo_pass/logo_layout.h"

namespace kamata::render {

// How a primitive meets what is under it (the chip's ALPHA register: 0x44 is source over, 0x48 is added by the alpha); the alpha channel is the source's in both.
enum class Mix : std::uint8_t { Over, Add };

// What the shader reads for one primitive (logo.hlsl `GpuPrim`): two corners (a rectangle's, or a triangle's first two), the texture coordinates (a triangle's third corner rides in the first two), the straight
// colour and alpha, the kind and the descriptor set entry of the picture to sample.
struct GpuPrim {
  float p0[2], p1[2];
  float uv[4];
  float colour[4];
  float spare0;   // fills the record to 64 bytes, unread
  std::uint32_t kind;
  std::uint32_t image;
  std::uint32_t spare1;
};
static_assert(sizeof(GpuPrim) == 64, "the primitive record is the shader's");

// A run of primitives of one blend: one draw.
struct Run {
  Mix mix;
  std::uint32_t first, count;
};

// All of them are drawn after the model's environment list.
struct LogoField {
  std::vector<GpuPrim> prims;
  std::vector<Run> runs;
};

// The room for one field: the dots' triangles, the sprites, the points and the shade.
inline constexpr std::size_t kMaxLogoPrims = kMaxLogoTriangles + kMaxLogoSprites + kMaxLogoPoints + 1;

// The field of `draw`: the sprites, the points, the shade and the streaks' triangles. A sprite names image `i` of the logo's images, descriptor entry `LOGO_SLOT_IMAGE + i`, of `imageCount`. Fails, saying which,
// for a draw over the capacity or a sprite that names an image there is not.
core::Outcome<LogoField> buildLogoField(const LogoDraw& draw, std::uint32_t imageCount);

}  // namespace kamata::render
