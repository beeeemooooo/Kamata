#pragma once
// RT lighting L3 (docs/status/rt/l3.md): the objects' probe pass, one compute dispatch a frame before the scene's pass (shaders/rt_probe.hlsl). Made only with RT lighting on.
#include <cstdint>
#include <memory>

#include "render/raytrace/ray_trace_scene.h"
#include "rhi/gpu.h"

namespace kamata::render {

// What the pass is given once per scene, from the bake: the hemisphere's colours (exposure applied), the lamp grid and the ray set's size.
struct RtProbeParams {
  float sky[3] = {};
  float ground[3] = {};
  float fill[3] = {};   // the vertical-face fill (exposure applied; zero on a course with no sun)
  float gridOrigin[3] = {};
  float gridCell = 1.0f;
  std::uint32_t gridDim[3] = {1, 1, 1};
  std::uint32_t lamps = 0;
  std::uint32_t rays = 0;
};

class RtProbePass {
 public:
  explicit RtProbePass(rhi::Device& device);
  ~RtProbePass();
  // Probes the first `count` transforms of unit `unit`'s list (`RayTraceScene::probeList`, filled by the caller) into `scene.probes(unit)`, after the unit's structure is built (`RayTraceScene::record`).
  // `transformsDescriptor` is the heap index of the scene's transforms (a structured buffer of two row matrices a transform). `lightStream` is the course's baked light, which a probe ray that hits the course reads. Declares
  // the resource uses it needs (the scene's buffers, the stream, the probes); leaves the probes readable by every stage. Its time is in the scope `kRtProbePassName`.
  void record(rhi::CommandList& cl, RayTraceScene& scene, unsigned unit, std::uint32_t transformsDescriptor, rhi::Buffer& lightStream, std::uint32_t count, const RtProbeParams& params);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::render
