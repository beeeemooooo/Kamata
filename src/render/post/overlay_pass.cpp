#include "render/post/overlay_pass.h"

#include <utility>

#include "render/post/fullscreen.h"
#include "render/post/post_layout.h"
#include "rhi/error.h"

#include "g_overlay_ps.h"

namespace kamata::render {

namespace {

constexpr rhi::Layout kOverlayLayout = rhi::makeLayout("overlay", /*graphics*/ true, {rhi::constantsParam(0, 1)});

}  // namespace

struct OverlayPass::Impl {
  SceneTargets targets;
  std::shared_ptr<rhi::Texture> overlay;
  std::shared_ptr<rhi::DescriptorSet> set;
  std::shared_ptr<rhi::Pipeline> pipeline;
};

OverlayPass::OverlayPass(rhi::Device& device, const SceneTargets& targets, std::shared_ptr<rhi::Texture> overlay) : impl_(std::make_unique<Impl>()) {
  if (const char* problem = sceneTargetsProblem(targets)) rhi::fail(rhi::kLimitExceeded, problem, __FILE__, __LINE__);
  if (!overlay || overlay->desc().fmt != rhi::Format::RGBA8Unorm || overlay->width() != targets.width || overlay->height() != targets.height) rhi::fail(rhi::kLimitExceeded, "overlay: the picture is not RGBA8 of the scene's size", __FILE__, __LINE__);
  Impl& m = *impl_;
  m.targets = targets;
  m.overlay = std::move(overlay);
  m.set = device.createDescriptorSet(OVERLAY_SLOT_PICTURE + 1, "overlay");
  m.set->set(OVERLAY_SLOT_PICTURE, m.overlay.get());
  rhi::GraphicsDesc pipe = fullscreenPipeline(kOverlayLayout, {"overlay-ps", rhi::ShaderStage::Pixel, g_overlay_ps, sizeof g_overlay_ps});
  pipe.colorFormats[0] = rhi::Format::RGBA16F;
  pipe.blend[0] = {true, rhi::BlendFactor::One, rhi::BlendFactor::InvSrcAlpha, rhi::BlendFactor::Zero, rhi::BlendFactor::One, rhi::BlendOp::Add, rhi::BlendOp::Add, 0x7};   // colour only: the alpha stays
  m.pipeline = device.graphicsPipeline(pipe);
}

OverlayPass::~OverlayPass() = default;

core::Status OverlayPass::record(rhi::CommandList& cl) {
  Impl& m = *impl_;
  cl.use(m.overlay.get(), rhi::UseShaderRead);
  cl.use(m.targets.colour.get(), rhi::UseRenderTarget);
  rhi::PassDesc pass;
  pass.colors[0] = {m.targets.colour.get(), rhi::PassDesc::Keep, {}};
  cl.beginPass(pass);
  cl.bindLayout(kOverlayLayout);
  cl.setPipeline(m.pipeline.get());
  cl.setViewport({0.0f, 0.0f, static_cast<float>(m.targets.width), static_cast<float>(m.targets.height)});
  cl.setScissor({0, 0, static_cast<std::int32_t>(m.targets.width), static_cast<std::int32_t>(m.targets.height)});
  const std::uint32_t base = m.set->baseIndex();
  cl.setConstants(0, &base, 1);
  cl.draw(3, 0);
  cl.endPass();
  return core::done();
}

}  // namespace kamata::render
