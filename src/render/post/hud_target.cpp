#include "render/post/hud_target.h"

namespace kamata::render {

std::shared_ptr<rhi::Texture> makeHudTarget(rhi::Device& device, std::uint32_t width, std::uint32_t height) {
  rhi::TextureDesc d;
  d.fmt = rhi::Format::RGBA8Unorm;
  d.w = width;
  d.h = height;
  d.usage = rhi::UseRenderTarget | rhi::UseShaderRead;
  d.name = "hud";
  return device.createTexture(d);
}

rhi::PassDesc hudPass(rhi::Texture& hud) {
  rhi::PassDesc pass;
  pass.colors[0] = {&hud, rhi::PassDesc::Clear, {0.0f, 0.0f, 0.0f, 0.0f}};
  return pass;
}

}  // namespace kamata::render
