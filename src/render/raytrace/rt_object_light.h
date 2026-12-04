#pragma once
// RT lighting L3/L4 (docs/status/rt/l3.md, l4.md): the owner of what the objects' light and the per-frame lamp shadows read of the bake: the lamp grid (the street lamps, exposure folded into their colours), the materials'
// bounce albedo, the probe pass and its scene-wide parameters. Made once at the scene's load, with the bake and after the scene's ray-traced world, by its constructor; the executor holds it and asks it for the
// probes of each frame. "Are the objects lit" is one decision, the frontend's (`RayTracingFrame::objectsLit`): an executor that holds no owner for such a frame refuses it.
#include <cstdint>
#include <memory>
#include <span>

#include "render/frontend/rt_lighting.h"
#include "render/raytrace/ray_trace_scene.h"
#include "rhi/gpu.h"

namespace kamata::render {

class RtObjectLight {
 public:
  // Uploads the bake's lamp grid and albedo, makes the probe pass and binds them into `scene`'s sets (`RayTraceScene::setObjectLight`, once per scene). `maxProbes` is the most transforms a frame holds. Throws rhi::Error.
  RtObjectLight(rhi::Device& device, RayTraceScene& scene, const RtLightingBake& bake, std::uint32_t maxProbes);
  ~RtObjectLight();
  RtObjectLight(const RtObjectLight&) = delete;
  RtObjectLight& operator=(const RtObjectLight&) = delete;

  // Probes `transforms` (ascending transform indices, each once: a deterministic list) of unit `unit` against the finished structure of this frame, before the scene's pass. `transformsDescriptor` is the heap index of the
  // scene's transform table, `lightStream` the course's baked light. Records nothing when the list is empty.
  void recordProbes(rhi::CommandList& cl, RayTraceScene& scene, unsigned unit, std::uint32_t transformsDescriptor, rhi::Buffer& lightStream, std::span<const std::uint32_t> transforms);

  // Every GPU object it holds goes to the device's retire queue after `afterFence`: frames in flight may still read them. Its buffers are empty afterwards.
  void retire(rhi::Device& device, std::uint64_t afterFence);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::render
