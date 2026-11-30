#include "render/pass_names.h"
#include "render/post/compose_pass.h"

#include <string>
#include <utility>

#include "render/post/fullscreen.h"
#include "render/post/post_layout.h"
#include "rhi/error.h"

#include "g_compose_ps.h"

namespace kamata::render {

namespace {

constexpr rhi::Layout kComposeLayout = rhi::makeLayout("compose", /*graphics*/ true, {rhi::constantsParam(0, 4)});

}  // namespace

struct ComposePass::Impl {
  std::array<std::shared_ptr<rhi::Texture>, 2> pictures;
  std::shared_ptr<rhi::Texture> hud;
  std::shared_ptr<rhi::DescriptorSet> set;
  std::shared_ptr<rhi::Pipeline> pipeline;
};

ComposePass::ComposePass(rhi::Device& device, const std::array<std::shared_ptr<rhi::Texture>, 2>& pictures, std::shared_ptr<rhi::Texture> hud)
    : impl_(std::make_unique<Impl>()) {
  Impl& m = *impl_;
  const auto require = [](bool ok, const char* what) {
    if (!ok) rhi::fail(rhi::kLimitExceeded, what, __FILE__, __LINE__);
  };
  require(hud && pictures[0] && pictures[1], "compose: a picture or the HUD target is missing");
  require(hud->desc().fmt == rhi::Format::RGBA8Unorm, "compose: the HUD target is not RGBA8");
  for (const auto& picture : pictures) {
    require(picture->desc().fmt == rhi::Format::RGBA16F, "compose: a picture is not RGBA16F");
    require(picture->width() == hud->width() && picture->height() == hud->height(), "compose: a picture and the HUD target differ in size");
  }
  m.pictures = pictures;
  m.hud = std::move(hud);
  m.set = device.createDescriptorSet(COMPOSE_SLOT_HUD + 1, "compose");
  m.set->set(COMPOSE_SLOT_PICTURE, m.pictures[0].get());
  m.set->set(COMPOSE_SLOT_PICTURE + 1, m.pictures[1].get());
  m.set->set(COMPOSE_SLOT_HUD, m.hud.get());
  m.pipeline = device.graphicsPipeline(fullscreenPipeline(kComposeLayout, {"compose-ps", rhi::ShaderStage::Pixel, g_compose_ps, sizeof g_compose_ps}));
}

ComposePass::~ComposePass() = default;

core::Status ComposePass::record(rhi::CommandList& cl, const rhi::Texture& picture, rhi::Texture& target) {
  const Impl& m = *impl_;
  if (target.width() != m.hud->width() || target.height() != m.hud->height()) {
    return core::failed("compose: the target is " + std::to_string(target.width()) + "x" + std::to_string(target.height()) + " and the pictures are " +
                        std::to_string(m.hud->width()) + "x" + std::to_string(m.hud->height()));
  }
  return record(cl, picture, target, 0, 0);
}

core::Status ComposePass::record(rhi::CommandList& cl, const rhi::Texture& picture, rhi::Texture& target, std::uint32_t x, std::uint32_t y, bool mirrored) {
  Impl& m = *impl_;
  const unsigned which = &picture == m.pictures[0].get() ? 0u : (&picture == m.pictures[1].get() ? 1u : 2u);
  if (which == 2) return core::failed("compose: the picture is not one this pass was made with");
  if (target.desc().fmt != rhi::Format::RGBA8Unorm) return core::failed("compose: the target is not RGBA8");
  if (x + m.hud->width() > target.width() || y + m.hud->height() > target.height()) {
    return core::failed("compose: the pictures are " + std::to_string(m.hud->width()) + "x" + std::to_string(m.hud->height()) + " at " + std::to_string(x) + "," + std::to_string(y) + " and the target is " +
                        std::to_string(target.width()) + "x" + std::to_string(target.height()));
  }
  cl.beginScope(kComposePassName);  // the frame log's compose column (render/present/plan/frame_log.h)
  cl.use(m.pictures[which].get(), rhi::UseShaderRead);
  cl.use(m.hud.get(), rhi::UseShaderRead);
  cl.use(&target, rhi::UseRenderTarget);
  rhi::PassDesc pass;
  pass.colors[0] = {&target, rhi::PassDesc::Keep, {}};  // every pixel of the picture's part is written
  cl.beginPass(pass);
  cl.bindLayout(kComposeLayout);
  cl.setPipeline(m.pipeline.get());
  const float w = static_cast<float>(m.hud->width()), h = static_cast<float>(m.hud->height());
  cl.setViewport({static_cast<float>(x), static_cast<float>(y), w, h});
  cl.setScissor({static_cast<std::int32_t>(x), static_cast<std::int32_t>(y), static_cast<std::int32_t>(x + m.hud->width()), static_cast<std::int32_t>(y + m.hud->height())});
  const std::uint32_t words[4] = {m.set->baseIndex(), which | (mirrored ? COMPOSE_FLAG_MIRRORED : 0u), x, y};
  cl.setConstants(0, words, 4);
  cl.draw(3, 0);
  cl.endPass();
  cl.endScope();
  return core::done();
}

}  // namespace kamata::render
