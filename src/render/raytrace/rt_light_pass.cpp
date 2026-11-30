#include "render/raytrace/rt_light_pass.h"

#include <cstring>

#include "render/frontend/rt_light_values.h"
#include "render/pass_names.h"
#include "render/raytrace/rt_debug_pass.h"   // rtInverse
#include "render/raytrace/rt_layout.h"
#include "render/raytrace/rt_scale.h"

#include "g_rt_lights_ps.h"
#include "g_rt_lights_vs.h"

namespace kamata::render {

namespace {

constexpr int kRootWords = 4 + 16 + 4 + 4 + 4;   // heap base, depth index, width, height, the inverse, the camera and bias, the limits, the counts
constexpr rhi::Layout kLayout = rhi::makeLayout("rt-lights", /*graphics*/ true, {rhi::constantsParam(0, kRootWords)});

struct RootWords {
  std::uint32_t heapBase, depthIndex, width, height;
  float inverse[16];
  float cameraAndBias[4];
  float limits[4];
  std::uint32_t counts[4];
};
static_assert(sizeof(RootWords) == kRootWords * 4);

}  // namespace

struct RtLightPass::Impl {
  Impl(rhi::Device& device, rhi::Format colourFormat, rhi::Format reactiveFormat) : device(&device) {
    rhi::GraphicsDesc d;
    d.layout = &kLayout;
    d.vs = {"rt-lights-vs", rhi::ShaderStage::Vertex, g_rt_lights_vs, sizeof g_rt_lights_vs};
    d.ps = {"rt-lights-ps", rhi::ShaderStage::Pixel, g_rt_lights_ps, sizeof g_rt_lights_ps};
    d.colorFormats[0] = colourFormat;
    d.colorFormats[1] = reactiveFormat;
    d.depthFormat = rhi::Format::Unknown;
    d.depthStencil.depthTest = false;
    d.depthStencil.depthWrite = false;
    d.raster.cull = rhi::CullMode::None;
    // The picture is multiplied by the shader's factor (1 plus the light's contribution): destination times source colour; the alpha is not written. The reactive mask is added to (it saturates at 1).
    d.blend[0] = {true, rhi::BlendFactor::Zero, rhi::BlendFactor::SrcColor, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendOp::Add, rhi::BlendOp::Add, 0x7};
    d.blend[1] = {true, rhi::BlendFactor::One, rhi::BlendFactor::One, rhi::BlendFactor::One, rhi::BlendFactor::One, rhi::BlendOp::Add, rhi::BlendOp::Add, 0x1};
    pipeline = device.graphicsPipeline(d);
  }
  rhi::Device* device;
  std::shared_ptr<rhi::Pipeline> pipeline;
};

RtLightPass::RtLightPass(rhi::Device& device, rhi::Format colourFormat, rhi::Format reactiveFormat) : impl_(std::make_unique<Impl>(device, colourFormat, reactiveFormat)) {}
RtLightPass::~RtLightPass() {
  if (impl_ && impl_->pipeline) impl_->device->retireForTeardown(std::move(impl_->pipeline));
}

void RtLightPass::record(rhi::CommandList& cl, RayTraceScene& scene, unsigned unit, const FrameConstants& frame, std::uint32_t lights, std::uint32_t phase, rhi::Texture& colour, rhi::Texture& reactive, rhi::Texture& depth,
                         std::uint32_t depthIndex, std::uint32_t width, std::uint32_t height) {
  RootWords words{};
  words.heapBase = scene.set(unit).baseIndex();
  words.depthIndex = depthIndex;
  words.width = width;
  words.height = height;
  const core::Mat4 inverse = rtInverse(frame.viewProjection);   // (the one the depth was drawn with: the jittered)
  std::memcpy(words.inverse, &inverse.row[0].x, sizeof words.inverse);
  words.cameraAndBias[0] = frame.cameraPosition.x;
  words.cameraAndBias[1] = frame.cameraPosition.y;
  words.cameraAndBias[2] = frame.cameraPosition.z;
  words.cameraAndBias[3] = kRtBiasPerDistance;
  words.limits[0] = kRtBias;
  words.limits[1] = kRtPlanarityTolerance;
  words.limits[2] = kRtLightClearance;
  words.limits[3] = kRtLightMinFacing;
  words.counts[0] = lights;
  words.counts[1] = kRtLightsPerPixel;
  words.counts[2] = phase;
  cl.beginScope(kRtShadowsPassName);
  cl.use(&scene.vertices(), rhi::UseVertex | rhi::UseShaderRead);
  cl.use(&scene.indices(), rhi::UseIndex | rhi::UseShaderRead);
  cl.use(&depth, rhi::UseShaderRead);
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
  cl.endScope();
}

}  // namespace kamata::render
