#include "render/post/fullscreen.h"

#include "g_fullscreen_vs.h"

namespace kamata::render {

rhi::GraphicsDesc fullscreenPipeline(const rhi::Layout& layout, const rhi::ShaderRef& pixelShader) {
  rhi::GraphicsDesc d;
  d.layout = &layout;
  d.vs = {"fullscreen-vs", rhi::ShaderStage::Vertex, g_fullscreen_vs, sizeof g_fullscreen_vs};
  d.ps = pixelShader;
  d.depthFormat = rhi::Format::Unknown;
  d.depthStencil.depthTest = false;
  d.depthStencil.depthWrite = false;
  d.raster.cull = rhi::CullMode::None;
  return d;
}

}  // namespace kamata::render
