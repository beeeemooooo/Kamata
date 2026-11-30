#include "render/screen_pass/detail/screen_quads.h"

#include <string>
#include <utility>

namespace kamata::render {

core::Outcome<ScreenQuads> buildScreenQuads(const ScreenDraw& draw, std::uint32_t imageCount) {
  using Result = core::Outcome<ScreenQuads>;
  if (!withinCapacity(draw)) return Result::failure(std::to_string(draw.quads.size()) + " primitives are more than the " + std::to_string(kMaxScreenQuads) + " a picture holds");
  ScreenQuads out;
  out.quads.reserve(draw.quads.size());
  for (std::size_t i = 0; i < draw.quads.size(); ++i) {
    const ScreenQuad& quad = draw.quads[i];
    if (quad.image != kNoScreenImage && quad.image != kDrawnScreenImage && quad.image >= imageCount) {
      return Result::failure("primitive " + std::to_string(i) + " names image " + std::to_string(quad.image) + " of " + std::to_string(imageCount));
    }
    GpuScreenQuad record{};
    for (std::size_t c = 0; c < quad.corners.size(); ++c) {
      const ScreenCorner& corner = quad.corners[c];
      if (!(corner.q > 0.0f)) return Result::failure("primitive " + std::to_string(i) + " has a texture coordinate whose q is not above zero");
      record.corners[c] = {{corner.x, corner.y, corner.s, corner.t}, {corner.q, 0.0f, 0.0f, 0.0f}, {corner.red, corner.green, corner.blue, corner.alpha}};
    }
    record.image = quad.image == kNoScreenImage ? SCREEN_NO_IMAGE : (quad.image == kDrawnScreenImage ? SCREEN_SLOT_DRAWN : SCREEN_SLOT_IMAGE + quad.image);
    record.flags = (quad.filter == ScreenFilter::Linear ? SCREEN_FLAG_LINEAR : 0u) | (quad.wrap == ScreenWrap::Repeat ? SCREEN_FLAG_REPEAT : 0u) | (quad.blend == ScreenBlend::Multiply ? SCREEN_FLAG_MULTIPLY : 0u);
    const bool readsDrawn = quad.image == kDrawnScreenImage;
    if (out.runs.empty() || out.runs.back().blend != quad.blend || out.runs.back().readsDrawn != readsDrawn) out.runs.push_back({quad.blend, static_cast<std::uint32_t>(out.quads.size()), 0, readsDrawn});
    out.quads.push_back(record);
    ++out.runs.back().count;
  }
  return Result::success(std::move(out));
}

}  // namespace kamata::render
