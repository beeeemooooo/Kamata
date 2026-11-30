#include "render/execute/background_fill.h"

#include "render/targets/scene_targets.h"

#include "g_background_fill_ps.h"
#include "g_background_fill_vs.h"

namespace kamata::render {

namespace {

constexpr rhi::Layout kFillLayout = rhi::makeLayout("background-fill", /*graphics*/ true, {rhi::constantsParam(0, 4)});

constexpr rhi::BlendDesc kNoWrite = {false, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendOp::Add, rhi::BlendOp::Add, 0};

}  // namespace

BackgroundFill::BackgroundFill(rhi::Device& device) {
  rhi::GraphicsDesc d;
  d.layout = &kFillLayout;
  d.vs = {"background-fill-vs", rhi::ShaderStage::Vertex, g_background_fill_vs, sizeof g_background_fill_vs};
  d.ps = {"background-fill-ps", rhi::ShaderStage::Pixel, g_background_fill_ps, sizeof g_background_fill_ps};
  d.colorFormats[0] = kSceneColourFormat;
  d.colorFormats[1] = kSceneMotionFormat;     // not written
  d.colorFormats[2] = kSceneReactiveFormat;   // not written
  d.blend[1] = kNoWrite;
  d.blend[2] = kNoWrite;
  d.depthFormat = kSceneDepthFormat;
  d.depthStencil.depthTest = false;
  d.depthStencil.depthWrite = false;
  d.raster.cull = rhi::CullMode::None;
  pipeline_ = device.graphicsPipeline(d);
}

void BackgroundFill::record(rhi::CommandList& cl, const core::Vec4& colour, float alpha, std::uint32_t width, std::uint32_t height) const {
  cl.bindLayout(kFillLayout);
  cl.setViewport({0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)});
  cl.setScissor({0, 0, static_cast<std::int32_t>(width), static_cast<std::int32_t>(height)});
  cl.setPipeline(pipeline_.get());
  const float root[4] = {colour.x, colour.y, colour.z, alpha};
  cl.setConstants(0, root, 4);
  cl.draw(3, 0);
}

}  // namespace kamata::render
