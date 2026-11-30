#include "render/frame/dissolve_recorder.h"

#include <string>

#include "render/pass_names.h"
#include "render/post/menu_over_pass.h"

namespace kamata::render {

struct DissolveRecorder::Impl {
  explicit Impl(rhi::Device& d) : device(d) {}
  rhi::Device& device;
  std::shared_ptr<rhi::Texture> picture;
  std::unique_ptr<MenuOverPass> pass;
  std::uint64_t fence = 0;   // the last list that read the picture
};

DissolveRecorder::DissolveRecorder(rhi::Device& device) : impl_(std::make_unique<Impl>(device)) {}

DissolveRecorder::~DissolveRecorder() = default;

rhi::Texture& DissolveRecorder::scratch(std::uint32_t width, std::uint32_t height) {
  Impl& m = *impl_;
  if (!m.picture || m.picture->width() != width || m.picture->height() != height) {
    if (m.picture) m.device.flush();   // the GPU is done with every list that used the old picture before it is released
    m.pass.reset();
    rhi::TextureDesc d;
    d.fmt = rhi::Format::RGBA8Unorm;
    d.w = width;
    d.h = height;
    d.usage = rhi::UseRenderTarget | rhi::UseShaderRead;
    d.name = "dissolve";
    m.picture = m.device.createTexture(d);
    m.pass = std::make_unique<MenuOverPass>(m.device, m.picture, MenuOverPass::Source::Opaque);
  }
  return *m.picture;
}

core::Outcome<std::uint64_t> DissolveRecorder::blend(rhi::Texture& output, float alpha, std::uint32_t finalUse) {
  using Result = core::Outcome<std::uint64_t>;
  Impl& m = *impl_;
  if (!m.pass) return Result::failure("dissolve: no picture was drawn into the scratch target");
  rhi::CommandList* cl = m.device.begin();
  cl->beginScope(kDissolvePassName);
  if (auto s = m.pass->record(*cl, output, alpha); !s.ok()) {
    cl->endScope();
    m.fence = m.device.submit(cl);   // the list goes back as far as it was recorded
    return Result::failure(s.error);
  }
  cl->use(&output, finalUse);
  cl->endScope();
  m.fence = m.device.submit(cl);
  return Result::success(m.fence);
}

}  // namespace kamata::render
