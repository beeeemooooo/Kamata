#pragma once
// THE LOOK CHECKPOINT'S SHADOW TEST (K9, docs/status/k9/look-check.md): a prototype that RT2 replaces. A full-screen ray-query pass after the scene's opaque draws that darkens the pixels the sun does not reach because a car, a prop
// or a scenery object is in the way (`shaders/rt_shadow.hlsl`). Made only when `RtOptions::shadows` is on; nothing of it exists otherwise.
#include <cstdint>
#include <memory>

#include "render/frontend/command_stream.h"
#include "render/raytrace/ray_trace_scene.h"
#include "rhi/gpu.h"

namespace kamata::render {

class RtShadowPass {
 public:
  // `colourFormat`: the format of the scene's colour target the pass darkens; `reactiveFormat`: the reactive mask's, which it raises where it darkens.
  RtShadowPass(rhi::Device& device, rhi::Format colourFormat, rhi::Format reactiveFormat);
  ~RtShadowPass();
  RtShadowPass(const RtShadowPass&) = delete;
  RtShadowPass& operator=(const RtShadowPass&) = delete;

  // Darkens `colour` (kept, drawn over) by the ray-traced sun shadow, in a scope named `kRtShadowsPassName`. `depth` is the scene's depth, which `depthIndex` names in the heap (the frame's descriptor set entry);
  // `sun` points towards the sun in the world. The unit's top-level structure has been built (`RayTraceScene::record`). Outside a render pass; the depth is left in the shader-read state.
  void record(rhi::CommandList& cl, RayTraceScene& scene, unsigned unit, const FrameConstants& frame, const core::Vec4& sun, rhi::Texture& colour, rhi::Texture& reactive, rhi::Texture& depth, std::uint32_t depthIndex, std::uint32_t width,
              std::uint32_t height);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::render
