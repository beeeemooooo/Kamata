#pragma once
// The pipeline of a pass that draws flat pictures (a screen's primitives, the logo's, a resolve): one RGBA8 target, no depth, no culling. The caller adds its blend.
#include "rhi/gpu.h"

namespace kamata::render {

inline rhi::GraphicsDesc flatPipeline(const rhi::Layout& layout, const rhi::ShaderRef& vs, const rhi::ShaderRef& ps) {
  rhi::GraphicsDesc d;
  d.layout = &layout;
  d.vs = vs;
  d.ps = ps;
  d.depthFormat = rhi::Format::Unknown;
  d.depthStencil.depthTest = false;
  d.depthStencil.depthWrite = false;
  d.raster.cull = rhi::CullMode::None;
  d.colorFormats[0] = rhi::Format::RGBA8Unorm;
  return d;
}

}  // namespace kamata::render
