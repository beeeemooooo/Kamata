#include "render/targets/scene_targets.h"

namespace kamata::render {

namespace {

// The colour is cleared to black with alpha one (the picture's alpha is one).
const rhi::ClearValue kSceneColourClear = {{0, 0, 0, 1.0f}, 0.0f, 0};
// The depth is cleared to the far plane (reversed-Z) with the mark set: the cleared picture's alpha is one.
const rhi::ClearValue kSceneDepthClear = {{0, 0, 0, 0}, 0.0f, kMarkStencilBit};

std::shared_ptr<rhi::Texture> makeTarget(rhi::Device& device, rhi::Format format, std::uint32_t width, std::uint32_t height, std::uint32_t usage, const char* name, const rhi::ClearValue& clear = {}) {
  rhi::TextureDesc d;
  d.fmt = format;
  d.w = width;
  d.h = height;
  d.usage = usage;
  d.name = name;
  d.clear = clear;
  return device.createTexture(d);
}

const char* problemOf(const std::shared_ptr<rhi::Texture>& texture, rhi::Format format, const SceneTargets& targets, const char* missing, const char* wrong) {
  if (!texture) return missing;
  if (texture->desc().fmt != format || texture->width() != targets.width || texture->height() != targets.height) return wrong;
  return nullptr;
}

}  // namespace

SceneTargets makeSceneTargets(rhi::Device& device, std::uint32_t width, std::uint32_t height) {
  SceneTargets t;
  t.width = width;
  t.height = height;
  t.colour = makeTarget(device, kSceneColourFormat, width, height, rhi::UseRenderTarget | rhi::UseShaderRead, "scene colour", kSceneColourClear);
  t.motion = makeTarget(device, kSceneMotionFormat, width, height, rhi::UseRenderTarget | rhi::UseShaderRead, "motion vectors");
  t.reactive = makeTarget(device, kSceneReactiveFormat, width, height, rhi::UseRenderTarget | rhi::UseShaderRead, "reactive mask");
  t.depth = makeTarget(device, kSceneDepthFormat, width, height, rhi::UseDepthStencil | rhi::UseShaderRead, "scene depth", kSceneDepthClear);
  return t;
}

const char* sceneTargetsProblem(const SceneTargets& t) {
  if (const char* p = problemOf(t.colour, kSceneColourFormat, t, "the scene colour is missing", "the scene colour is not RGBA16F of the targets' size")) return p;
  if (const char* p = problemOf(t.motion, kSceneMotionFormat, t, "the motion vectors are missing", "the motion vectors are not RG16F of the targets' size")) return p;
  if (const char* p = problemOf(t.reactive, kSceneReactiveFormat, t, "the reactive mask is missing", "the reactive mask is not R8 of the targets' size")) return p;
  return problemOf(t.depth, kSceneDepthFormat, t, "the scene depth is missing", "the scene depth is not D32S8 of the targets' size");
}

}  // namespace kamata::render
