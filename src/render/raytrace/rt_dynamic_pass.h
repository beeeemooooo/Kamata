#pragma once
// RT lighting L4 (docs/status/rt/l4.md; `shaders/rt_dynamic.hlsl`): the light that changes every frame, added after the scene's pass. A full-screen pass that multiplies the picture by (L + D) / L, where L is the light the
// scene's pixel shaders stored in the scene pass's light target and D the cars' lights (shadowed) minus the street lamps that an object shades. Made at the scene's load under RT lighting, recorded only for a frame that has
// cars' lights or lamps.
#include <cstdint>
#include <memory>

#include "render/frontend/command_stream.h"
#include "render/frontend/rt_lighting.h"
#include "render/raytrace/ray_trace_scene.h"
#include "rhi/gpu.h"

namespace kamata::render {

class RtDynamicPass {
 public:
  RtDynamicPass(rhi::Device& device, rhi::Format colourFormat, rhi::Format reactiveFormat);
  ~RtDynamicPass();
  RtDynamicPass(const RtDynamicPass&) = delete;
  RtDynamicPass& operator=(const RtDynamicPass&) = delete;

  // Multiplies `colour` (kept) in a scope named `kRtShadowsPassName` (the frame log's rt_shadows column). `lightTarget` is the scene pass's fourth target, which the pass reads through the unit's set (`RT_SLOT_LIGHT_TARGET`);
  // `reactive` is raised where the pass changes the light (what moves against the road: the temporal resolve keeps no history of it); `lights` the frame's cars' lights in the unit's list, `lamps` the bake's grid (null or empty: no lamp shadows). Outside a render pass; leaves the depth and the light target readable.
  void record(rhi::CommandList& cl, RayTraceScene& scene, unsigned unit, const FrameConstants& frame, std::uint32_t lights, const RtLampGrid* lamps, rhi::Texture& colour, rhi::Texture& reactive, rhi::Texture& lightTarget, rhi::Texture& depth,
              std::uint32_t depthIndex, std::uint32_t width, std::uint32_t height);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::render
