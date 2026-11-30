#include "render/pass_names.h"
#include "render/post/taa_pass.h"

#include <string>

#include "render/post/fullscreen.h"
#include "render/post/post_layout.h"
#include "rhi/error.h"

#include "g_taa_ps.h"

namespace kamata::render {

namespace {

constexpr std::uint32_t kRootWords = 1 + sizeof(TaaConstants) / 4;  // the set's heap base, then the plan's constants
constexpr rhi::Layout kTaaLayout = rhi::makeLayout("taa", /*graphics*/ true, {rhi::constantsParam(0, kRootWords)});

}  // namespace

struct TaaPass::Impl {
  SceneTargets targets;
  std::array<std::shared_ptr<rhi::Texture>, 2> history;
  std::shared_ptr<rhi::DescriptorSet> set;
  std::shared_ptr<rhi::Pipeline> pipeline;
  bool written = false;  // a resolve was recorded: the history textures hold a picture
};

TaaPass::TaaPass(rhi::Device& device, const SceneTargets& targets) : impl_(std::make_unique<Impl>()) {
  if (const char* problem = sceneTargetsProblem(targets)) rhi::fail(rhi::kLimitExceeded, problem, __FILE__, __LINE__);
  Impl& m = *impl_;
  m.targets = targets;
  rhi::TextureDesc desc;
  desc.fmt = rhi::Format::RGBA16F;
  desc.w = targets.width;
  desc.h = targets.height;
  desc.usage = rhi::UseRenderTarget | rhi::UseShaderRead;
  desc.name = "taa history 0";
  m.history[0] = device.createTexture(desc);
  desc.name = "taa history 1";
  m.history[1] = device.createTexture(desc);

  m.set = device.createDescriptorSet(TAA_SLOT_HISTORY + 2, "taa");
  m.set->set(TAA_SLOT_COLOUR, targets.colour.get());
  m.set->set(TAA_SLOT_DEPTH, targets.depth.get());
  m.set->set(TAA_SLOT_MOTION, targets.motion.get());
  m.set->set(TAA_SLOT_REACTIVE, targets.reactive.get());
  m.set->set(TAA_SLOT_HISTORY, m.history[0].get());
  m.set->set(TAA_SLOT_HISTORY + 1, m.history[1].get());

  rhi::GraphicsDesc pipe = fullscreenPipeline(kTaaLayout, {"taa-ps", rhi::ShaderStage::Pixel, g_taa_ps, sizeof g_taa_ps});
  pipe.colorFormats[0] = rhi::Format::RGBA16F;
  m.pipeline = device.graphicsPipeline(pipe);
}

TaaPass::~TaaPass() = default;

std::shared_ptr<rhi::Texture> TaaPass::resolved(const TaaPlan& plan) const { return impl_->history[plan.next.resolved == 1 ? 1 : 0]; }

std::array<std::shared_ptr<rhi::Texture>, 2> TaaPass::pictures() const { return impl_->history; }

core::Status TaaPass::record(rhi::CommandList& cl, const TemporalFrame& frame) {
  Impl& m = *impl_;
  const TaaConstants& c = frame.plan.constants;
  if (c.width != m.targets.width || c.height != m.targets.height) {
    return core::failed("the plan was made for " + std::to_string(c.width) + "x" + std::to_string(c.height) + " and the resolve is for " + std::to_string(m.targets.width) + "x" +
                        std::to_string(m.targets.height));
  }
  if (c.historyRead > 1) return core::failed("the plan reads history texture " + std::to_string(c.historyRead) + ", and there are two");
  if (c.historyValid != 0 && !m.written) return core::failed("the plan blends a history this resolve has not written: start from a default TaaHistory");

  const unsigned read = c.historyRead;
  cl.beginScope(kResolvePassName);  // the frame log's resolve column (render/present/plan/frame_log.h)
  cl.use(m.targets.colour.get(), rhi::UseShaderRead);
  cl.use(m.targets.depth.get(), rhi::UseShaderRead);
  cl.use(m.targets.motion.get(), rhi::UseShaderRead);
  cl.use(m.targets.reactive.get(), rhi::UseShaderRead);
  cl.use(m.history[read].get(), rhi::UseShaderRead);
  cl.use(m.history[1 - read].get(), rhi::UseRenderTarget);
  rhi::PassDesc pass;
  pass.colors[0] = {m.history[1 - read].get(), rhi::PassDesc::Keep, {}};  // every pixel is written
  cl.beginPass(pass);
  cl.bindLayout(kTaaLayout);
  cl.setPipeline(m.pipeline.get());
  cl.setViewport({0.0f, 0.0f, static_cast<float>(m.targets.width), static_cast<float>(m.targets.height)});
  cl.setScissor({0, 0, static_cast<std::int32_t>(m.targets.width), static_cast<std::int32_t>(m.targets.height)});
  const std::uint32_t base = m.set->baseIndex();
  cl.setConstants(0, &base, 1, 0);
  cl.setConstants(0, &c, sizeof(TaaConstants) / 4, 1);
  cl.draw(3, 0);
  cl.endPass();
  cl.endScope();
  m.written = true;
  return core::done();
}

}  // namespace kamata::render
