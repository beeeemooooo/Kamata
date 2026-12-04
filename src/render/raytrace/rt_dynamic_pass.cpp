#include "render/raytrace/rt_dynamic_pass.h"

#include <cstdlib>
#include <cstring>

#include "render/frontend/rt_lighting_values.h"
#include "render/pass_names.h"
#include "render/raytrace/rt_debug_pass.h"   // rtInverse
#include "render/raytrace/rt_layout.h"
#include "render/raytrace/rt_scale.h"

#include "g_rt_dynamic_ps.h"
#include "g_rt_dynamic_vs.h"

namespace kamata::render {

namespace {

constexpr int kRootWords = 4 + 16 + 4 + 4 + 4 + 4 + 4;   // heap base, depth index, width, height, the inverse, the camera, the limits, the counts, the lamp grid's origin and cell and its dimensions
constexpr rhi::Layout kLayout = rhi::makeLayout("rt-dynamic", /*graphics*/ true, {rhi::constantsParam(0, kRootWords)});

struct RootWords {
  std::uint32_t heapBase, depthIndex, width, height;
  float inverse[16];
  float camera[4];
  float limits[4];
  std::uint32_t counts[4];
  float gridOriginCell[4];
  std::uint32_t gridDim[4];
};
static_assert(sizeof(RootWords) == kRootWords * 4);


}  // namespace

struct RtDynamicPass::Impl {
  Impl(rhi::Device& d, rhi::Format colourFormat, rhi::Format reactiveFormat) : device(&d) {
    rhi::GraphicsDesc g;
    g.layout = &kLayout;
    g.vs = {"rt-dynamic-vs", rhi::ShaderStage::Vertex, g_rt_dynamic_vs, sizeof g_rt_dynamic_vs};
    g.ps = {"rt-dynamic-ps", rhi::ShaderStage::Pixel, g_rt_dynamic_ps, sizeof g_rt_dynamic_ps};
    g.colorFormats[0] = colourFormat;
    g.colorFormats[1] = reactiveFormat;
    g.depthFormat = rhi::Format::Unknown;
    g.depthStencil.depthTest = false;
    g.depthStencil.depthWrite = false;
    g.raster.cull = rhi::CullMode::None;
    // The picture is multiplied by the shader's factor: destination times source colour; the alpha is not written.
    g.blend[0] = {true, rhi::BlendFactor::Zero, rhi::BlendFactor::SrcColor, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendOp::Add, rhi::BlendOp::Add, 0x7};
    g.blend[1] = {true, rhi::BlendFactor::One, rhi::BlendFactor::One, rhi::BlendFactor::One, rhi::BlendFactor::One, rhi::BlendOp::Add, rhi::BlendOp::Add, 0x1};   // (the mask is added to; it saturates at 1)
    pipeline = d.graphicsPipeline(g);
  }
  rhi::Device* device;
  std::shared_ptr<rhi::Pipeline> pipeline;
};

RtDynamicPass::RtDynamicPass(rhi::Device& device, rhi::Format colourFormat, rhi::Format reactiveFormat) : impl_(std::make_unique<Impl>(device, colourFormat, reactiveFormat)) {}
RtDynamicPass::~RtDynamicPass() {
  if (impl_ && impl_->pipeline) impl_->device->retireForTeardown(std::move(impl_->pipeline));
}

void RtDynamicPass::record(rhi::CommandList& cl, RayTraceScene& scene, unsigned unit, const FrameConstants& frame, std::uint32_t lights, const RtLampGrid* lamps, rhi::Texture& colour, rhi::Texture& reactive, rhi::Texture& lightTarget,
                           rhi::Texture& depth, std::uint32_t depthIndex, std::uint32_t width, std::uint32_t height) {
  const std::uint32_t lampCount = lamps != nullptr ? static_cast<std::uint32_t>(lamps->lamps.size()) : 0u;
  if (lights == 0 && lampCount == 0) return;
  scene.set(unit).set(RT_SLOT_LIGHT_TARGET, &lightTarget);
  RootWords words{};
  words.heapBase = scene.set(unit).baseIndex();
  words.depthIndex = depthIndex;
  words.width = width;
  words.height = height;
  const core::Mat4 inverse = rtInverse(frame.viewProjection);   // (the one the depth was drawn with: the jittered)
  std::memcpy(words.inverse, &inverse.row[0].x, sizeof words.inverse);
  words.camera[0] = frame.cameraPosition.x;
  words.camera[1] = frame.cameraPosition.y;
  words.camera[2] = frame.cameraPosition.z;
  words.limits[0] = kRtPlanarityTolerance;
  words.limits[1] = kRtDynamicLargestFactor;
  words.counts[0] = lights;
  words.counts[1] = lampCount;
  words.counts[2] = scene.set(unit).baseIndex() + RT_SLOT_LIGHT_TARGET;
  words.gridOriginCell[3] = 1.0f;
  words.gridDim[0] = words.gridDim[1] = words.gridDim[2] = 1;
  if (lampCount != 0) {
    for (int k = 0; k < 3; ++k) {
      words.gridOriginCell[k] = lamps->origin[k];
      words.gridDim[k] = lamps->dim[k];
    }
    words.gridOriginCell[3] = lamps->cell;
  }
  cl.beginScope(kRtShadowsPassName);
  cl.use(&scene.vertices(), rhi::UseVertex | rhi::UseShaderRead);
  cl.use(&scene.indices(), rhi::UseIndex | rhi::UseShaderRead);
  cl.use(&depth, rhi::UseShaderRead);
  cl.use(&lightTarget, rhi::UseShaderRead);
  cl.use(&colour, rhi::UseRenderTarget);
  cl.use(&reactive, rhi::UseRenderTarget);
  rhi::PassDesc pass;
  pass.colors[0] = {&colour, rhi::PassDesc::Keep, {0, 0, 0, 0}};
  pass.colors[1] = {&reactive, rhi::PassDesc::Keep, {0, 0, 0, 0}};
  cl.beginPass(pass);
  cl.bindLayout(kLayout);
  cl.setViewport({0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)});
  cl.setScissor({0, 0, static_cast<std::int32_t>(width), static_cast<std::int32_t>(height)});
  cl.setPipeline(impl_->pipeline.get());
  cl.setConstants(0, &words, kRootWords);
  cl.draw(3, 0);
  cl.endPass();
  cl.use(&lightTarget, rhi::UseRenderTarget);   // (the scene's pass goes on and draws into it)
  cl.endScope();
}

}  // namespace kamata::render
