#include "render/post/menu_over_pass.h"

#include <cstring>
#include <string>
#include <utility>

#include "render/post/fullscreen.h"
#include "render/post/post_layout.h"
#include "rhi/error.h"

#include "g_menu_over_ps.h"

namespace kamata::render {

namespace {

constexpr rhi::Layout kMenuOverLayout = rhi::makeLayout("menu-over", /*graphics*/ true, {rhi::constantsParam(0, 3)});

}  // namespace

struct MenuOverPass::Impl {
  std::shared_ptr<rhi::Texture> picture;
  Source source = Source::Premultiplied;
  std::shared_ptr<rhi::DescriptorSet> set;
  std::shared_ptr<rhi::Pipeline> pipeline;
};

MenuOverPass::MenuOverPass(rhi::Device& device, std::shared_ptr<rhi::Texture> picture, Source source) : impl_(std::make_unique<Impl>()) {
  if (!picture || picture->desc().fmt != rhi::Format::RGBA8Unorm) rhi::fail(rhi::kLimitExceeded, "menu over: the picture is not RGBA8", __FILE__, __LINE__);
  Impl& m = *impl_;
  m.picture = std::move(picture);
  m.source = source;
  m.set = device.createDescriptorSet(OVERLAY_SLOT_PICTURE + 1, "menu over");
  m.set->set(OVERLAY_SLOT_PICTURE, m.picture.get());
  rhi::GraphicsDesc pipe = fullscreenPipeline(kMenuOverLayout, {"menu-over-ps", rhi::ShaderStage::Pixel, g_menu_over_ps, sizeof g_menu_over_ps});
  pipe.colorFormats[0] = rhi::Format::RGBA8Unorm;
  pipe.blend[0] = {true, rhi::BlendFactor::One, rhi::BlendFactor::InvSrcAlpha, rhi::BlendFactor::Zero, rhi::BlendFactor::One, rhi::BlendOp::Add, rhi::BlendOp::Add, 0x7};   // colour only: the alpha stays
  m.pipeline = device.graphicsPipeline(pipe);
}

MenuOverPass::~MenuOverPass() = default;

core::Status MenuOverPass::record(rhi::CommandList& cl, rhi::Texture& output, float alpha) {
  Impl& m = *impl_;
  if (!(alpha >= 0.0f && alpha <= 1.0f)) return core::failed("menu over: the alpha is outside 0 to 1");
  if (output.desc().fmt != rhi::Format::RGBA8Unorm) return core::failed("menu over: the output is not RGBA8");
  if (output.width() != m.picture->width() || output.height() != m.picture->height()) {
    return core::failed("menu over: the output is " + std::to_string(output.width()) + "x" + std::to_string(output.height()) + " and the picture is " + std::to_string(m.picture->width()) + "x" + std::to_string(m.picture->height()));
  }
  cl.use(m.picture.get(), rhi::UseShaderRead);
  cl.use(&output, rhi::UseRenderTarget);
  rhi::PassDesc pass;
  pass.colors[0] = {&output, rhi::PassDesc::Keep, {}};
  cl.beginPass(pass);
  cl.bindLayout(kMenuOverLayout);
  cl.setPipeline(m.pipeline.get());
  cl.setViewport({0.0f, 0.0f, static_cast<float>(output.width()), static_cast<float>(output.height())});
  cl.setScissor({0, 0, static_cast<std::int32_t>(output.width()), static_cast<std::int32_t>(output.height())});
  std::uint32_t words[3] = {m.set->baseIndex(), 0, m.source == Source::Opaque ? 1u : 0u};
  std::memcpy(&words[1], &alpha, sizeof alpha);
  cl.setConstants(0, words, 3);
  cl.draw(3, 0);
  cl.endPass();
  return core::done();
}

}  // namespace kamata::render
