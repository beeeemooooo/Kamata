#include "render/logo_pass/detail/logo_glow_draw.h"

#include "render/frontend/logo_draw.h"

#include "g_logo_glow_ps.h"
#include "g_logo_glow_vs.h"

namespace kamata::render {
namespace {

// logo_glow.hlsl's root constants.
struct GlowRoot {
  std::uint32_t heapBase, picture, scaleX, scaleY, width, height, vertexAlpha, padding;
};

constexpr rhi::Layout kGlowLayout = rhi::makeLayout("logo-glow", /*graphics*/ true, {rhi::constantsParam(0, sizeof(GlowRoot) / 4)});

// The glow writes colour and alpha outright into a picture whose pass also holds the model's depth: no blend, and the depth is neither tested nor written (the game's glow draws over the plate too).
rhi::GraphicsDesc glowPipeline() {
  rhi::GraphicsDesc d;
  d.layout = &kGlowLayout;
  d.vs = {"logo-glow-vs", rhi::ShaderStage::Vertex, g_logo_glow_vs, sizeof g_logo_glow_vs};
  d.ps = {"logo-glow-ps", rhi::ShaderStage::Pixel, g_logo_glow_ps, sizeof g_logo_glow_ps};
  d.depthFormat = rhi::Format::D32F;
  d.depthStencil.depthTest = false;
  d.depthStencil.depthWrite = false;
  d.raster.cull = rhi::CullMode::None;
  d.colorFormats[0] = rhi::Format::RGBA8Unorm;
  return d;
}

}  // namespace

LogoGlowDraw::LogoGlowDraw(rhi::Device& device) : pipeline_(device.graphicsPipeline(glowPipeline())) {}

void LogoGlowDraw::record(rhi::CommandList& cl, std::uint32_t heapBase, std::uint32_t picture, std::uint32_t scale, std::uint32_t vertexAlpha, const rhi::Texture& target) {
  cl.bindLayout(kGlowLayout);
  cl.setViewport({0.0f, 0.0f, static_cast<float>(target.width()), static_cast<float>(target.height())});
  cl.setScissor({0, 0, static_cast<std::int32_t>(target.width()), static_cast<std::int32_t>(target.height())});
  cl.setPipeline(pipeline_.get());
  const GlowRoot root{heapBase, picture, scale, scale * kLogoRowsPerLine, target.width(), target.height(), vertexAlpha, 0};
  cl.setConstants(0, &root, sizeof root / 4);
  cl.draw(3, 0);
}

}  // namespace kamata::render
