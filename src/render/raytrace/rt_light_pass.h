#pragma once
// RT2 part 2: the ray-traced local lights (Kamata's addition, src/render/frontend/rt_light_values.h; `shaders/rt_lights.hlsl`). A full-screen pass after the scene that multiplies the picture by 1 + each light's unshadowed
// contribution and raises the reactive mask where a car, prop or scenery object took a light. Made only when the frame has lights.
#include <cstdint>
#include <memory>

#include "render/frontend/command_stream.h"
#include "render/raytrace/ray_trace_scene.h"
#include "rhi/gpu.h"

namespace kamata::render {

class RtLightPass {
 public:
  RtLightPass(rhi::Device& device, rhi::Format colourFormat, rhi::Format reactiveFormat);
  ~RtLightPass();
  RtLightPass(const RtLightPass&) = delete;
  RtLightPass& operator=(const RtLightPass&) = delete;

  // `phase` 0: the surfaces drawn so far when the course's glows are about to be (the course's: the depth holds nothing else yet); 1: only the surfaces of cars, props and scenery objects (a primary ray says what a pixel is), so that a pixel is lit once and a lamp's glow, drawn between the phases, is never lit.
  // Draws into `colour` and `reactive` (kept) in a scope named `kRtLightsPassName`. `depth` is the scene's depth, named by `depthIndex` in the heap. The unit's structure and lights buffer are filled (`RayTraceScene::record`).
  // Outside a render pass; the depth is left in the shader-read state.
  void record(rhi::CommandList& cl, RayTraceScene& scene, unsigned unit, const FrameConstants& frame, std::uint32_t lights, std::uint32_t phase, rhi::Texture& colour, rhi::Texture& reactive, rhi::Texture& depth, std::uint32_t depthIndex,
              std::uint32_t width, std::uint32_t height);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::render
