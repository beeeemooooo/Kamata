#pragma once
// RT lighting L2a: the load-time bake of the course's light (Kamata's addition; src/render/frontend/rt_lighting.h says what it is given, `shaders/rt_bake.hlsl` what it computes). One GPU compute dispatch over the course's
// vertices at race load, against a top-level structure of the course alone (rule: the sun's and the sky's and the lamps' rays see the static course; the frames' sun pass handles the props and the cars). The result is a
// per-vertex stream of two light values per vertex, one for each side (the side the vertex's stored normal points to, then the opposite), 24 bytes a vertex, drawn by the course pipeline (`KAMATA_RT_LIGHTING`).
// Made only with RT lighting on; waits for the GPU (the load's). Submit thread.
#include <cstdint>
#include <memory>

#include "render/frontend/rt_lighting.h"
#include "render/raytrace/ray_trace_scene.h"
#include "render/raytrace/rt_layout.h"
#include "rhi/gpu.h"

namespace kamata::render {

inline constexpr std::uint32_t kRtLightStreamStride = RT_LIGHT_STREAM_BYTES;   // two float3: the light of the side `+normal`, then of the side `-normal`

struct RtBakeStats {
  double gpuMs = 0;     // the dispatch's timestamps
  double cpuMs = 0;     // the whole call: the lists, the submit and the wait
  std::uint32_t vertices = 0;
  std::uint64_t streamBytes = 0;
  std::uint64_t inputBytes = 0;   // the lamp grid's buffers
};

// Bakes the light of the first `vertices` vertices of the scene's shared vertex buffer (the caller passes the end of the course's meshes, `max(baseVertex + count)`: where they sit in the buffer is not assumed, only the stream's size follows) (`scene.vertices()`; the caller says how many: the course's meshes' end) into a new buffer of `vertices * kRtLightStreamStride`
// bytes, in the vertex-buffer state. `scene` has finished building (its structures); its unit 0's top-level structure is rebuilt here, as the course alone (the next frame that uses the unit rebuilds it again).
// `tunnel`: one float a vertex (`vertices` of them: the game's tunnel weight), read by the bake and kept by the caller for the objects' probes.
std::shared_ptr<rhi::Buffer> bakeCourseLight(rhi::Device& device, RayTraceScene& scene, const RtLightingBake& input, std::uint32_t vertices, rhi::Buffer& tunnel, RtBakeStats& stats);

}  // namespace kamata::render
