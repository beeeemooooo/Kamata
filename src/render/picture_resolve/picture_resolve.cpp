#include "render/picture_resolve/picture_resolve.h"

#include "render/frontend/game_screen.h"
#include "render/targets/flat_pipeline.h"
#include "render/hud_pass/scale/hud_scale.h"
#include "render/picture_resolve/picture_resolve_layout.h"

#include "g_picture_resolve_ps.h"
#include "g_picture_resolve_vs.h"

namespace kamata::render {
namespace {

static_assert(PICTURE_LAYER_ROWS == kGameScreenRows && PICTURE_WIDTH == kGameScreenColumns && PICTURE_SHOWN_ROWS == kGameScreenShownRows, "the shader maps the game's screen");
static_assert(PICTURE_MAX_BOX_TAPS == kMaxBoxTaps, "the shader repeats the box filter's taps");

struct ResolveRoot {
  std::uint32_t picture;
  float outputWidth, outputHeight;
  float zoom, centreLine;   // the screen fill (screen_fill.h)
};
static_assert(sizeof(ResolveRoot) == 5 * 4, "the root constants are picture_resolve.hlsl's cbuffer Root, in its order: five words");
constexpr rhi::Layout kResolveLayout = rhi::makeLayout("picture-resolve", /*graphics*/ true, {rhi::constantsParam(0, sizeof(ResolveRoot) / 4)});

}  // namespace

std::uint32_t pictureScale(std::uint32_t outputWidth, std::uint32_t outputHeight) { return hudLayerScaleFor(outputWidth, outputHeight, static_cast<float>(kGameScreenColumns)); }

rhi::TextureDesc pictureDesc(std::uint32_t scale, const char* name) {
  rhi::TextureDesc d;
  d.fmt = rhi::Format::RGBA8Unorm;
  d.w = kGameScreenColumns * scale;
  d.h = kGameScreenRows * scale;
  d.usage = rhi::UseRenderTarget | rhi::UseShaderRead;
  d.name = name;
  return d;
}

PictureResolve::PictureResolve(rhi::Device& device) {
  pipeline_ = device.graphicsPipeline(flatPipeline(kResolveLayout, {"picture-resolve-vs", rhi::ShaderStage::Vertex, g_picture_resolve_vs, sizeof g_picture_resolve_vs},
                                                   {"picture-resolve-ps", rhi::ShaderStage::Pixel, g_picture_resolve_ps, sizeof g_picture_resolve_ps}));
}

void PictureResolve::record(rhi::CommandList& cl, rhi::Texture& picture, std::uint32_t heapIndex, rhi::Texture& output, const ScreenFill& fill) const {
  cl.use(&picture, rhi::UseShaderRead);
  cl.use(&output, rhi::UseRenderTarget);
  cl.beginPass({{{&output, rhi::PassDesc::Keep, {}}}});   // every pixel is written
  cl.bindLayout(kResolveLayout);
  cl.setViewport({0.0f, 0.0f, static_cast<float>(output.width()), static_cast<float>(output.height())});
  cl.setScissor({0, 0, static_cast<std::int32_t>(output.width()), static_cast<std::int32_t>(output.height())});
  cl.setPipeline(pipeline_.get());
  const ResolveRoot root{heapIndex, static_cast<float>(output.width()), static_cast<float>(output.height()), fill.zoom, fill.centreLine};
  cl.setConstants(0, &root, sizeof root / 4);
  cl.draw(3, 0);
  cl.endPass();
}

}  // namespace kamata::render
