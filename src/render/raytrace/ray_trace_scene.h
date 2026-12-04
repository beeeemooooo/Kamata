#pragma once
// The ray-traced world on the GPU (K9 RT1, docs/status/k9/rt1.md): the bottom-level structures of a scene, made once at load, and a top-level structure per frame unit, rebuilt each frame from the command stream's
// ray-tracing record (the scene's facts, not its draws). Made only when ray tracing is on: a renderer with it off holds none of this and records none of it.
//
// What the structures read are the scene's own vertex and index buffers (ranges of them, at offsets: no copy of the geometry). A hit shader reads the same buffers, the geometry rows (mesh, first index, material of
// each geometry of each variant) and the frame's instance info through the module's own descriptor set (`rt_layout.h`), so the scene's set and shader are untouched.
//
// Threading: the submit thread's, like the executor's. The constructor builds, compacts and waits (the load path); `record` only fills the unit's buffers and records the top-level build.
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "core/status.h"
#include "render/frontend/rt_frame.h"
#include "render/raytrace/rt_instance_list.h"
#include "render/raytrace/rt_names.h"
#include "rhi/gpu.h"

namespace kamata::render {

// Where a scene mesh sits in the shared buffers (`GpuScene::meshes`).
struct RtMeshPlace {
  std::int32_t baseVertex = 0;
  std::uint32_t firstIndex = 0;
};

// The scene's buffers the structures read ranges of: `vertices` holds `SceneVertex`s (60 bytes, the position first).
struct RtSceneBuffers {
  std::shared_ptr<rhi::Buffer> vertices, indices;
  std::vector<RtMeshPlace> meshes;   // by MeshId
};

// What the load made and cost (GPU times are timestamps around each list; bytes are what the structures are allocated at).
struct RtBuildStats {
  std::size_t structures = 0, geometries = 0, compacted = 0;   // `compacted`: the structures that were copied into a smaller one (a small one gains nothing: the driver allocates 64 KiB granules)
  std::uint64_t triangles = 0;
  std::uint64_t prebuildBytes = 0;     // the structures' results as they were made
  std::uint64_t finalBytes = 0;        // the results that are kept (compacted where it was worth it)
  std::uint64_t scratchBytes = 0;      // the transient scratch of the build (freed with the uncompacted structures)
  std::uint64_t tablesBytes = 0;       // the geometry rows
  double buildGpuMs = 0, compactGpuMs = 0;
};

class RayTraceScene {
 public:
  // Makes and builds the structures of `table`, compacts them, and makes `units` top-level structures (one per executor frame unit: a frame's instance buffer and structure must not be rewritten while the GPU reads
  // them). Throws rhi::Error for a device failure (including a device without ray queries). Submits two lists and waits for them.
  RayTraceScene(rhi::Device& device, RtGeometryTable table, RtSceneBuffers buffers, unsigned units);

  // The two halves of the same, for a load that keeps the submit thread's part short (RT2): the first makes and sizes the structures and the rows (what `createBlas` and `createBuffer` do: device calls that are free-threaded, and
  // reads of the scene buffers' fixed addresses) and may run on the loader's thread; `finish` builds, compacts, waits and makes the units, on the submit thread. `finish` is called once, with the scene's buffers' copies submitted
  // before it (the builds read them). A prepared scene that is dropped unfinished is retired like a finished one (`retire`, from the submit thread).
  struct PrepareOnly {};
  RayTraceScene(PrepareOnly, rhi::Device& device, RtGeometryTable table, RtSceneBuffers buffers);
  void finish(unsigned units);   // all of it now, waiting for the GPU (the tools' and the tests'; also what is left when a staged build is cut short)

  // The same in slices, with no wait (submit thread): `beginFinish` once, then `stepFinish(budgetMs)` until it says finished. A step records the builds of as many structures as take `budgetMs` of this thread's time (at
  // least one) and submits them; once the GPU has passed the last build the next step reads the compacted sizes, submits the compaction and makes the frame units. The queue orders every list after the copies of the scene's
  // buffers, which the caller has submitted before the first step. `finish` after some steps completes the rest.
  void beginFinish(unsigned units);
  bool stepFinish(double budgetMs);
  bool finished() const;
  // The newest fence of a list this scene submitted (0: none): what its objects must outlive when it is dropped.
  std::uint64_t lastSubmitted() const;
  ~RayTraceScene();
  RayTraceScene(const RayTraceScene&) = delete;
  RayTraceScene& operator=(const RayTraceScene&) = delete;

  const RtBuildStats& stats() const;
  unsigned units() const;
  std::uint32_t capacity() const;   // the instances of a top-level structure (`RtGeometryTable::maxInstances`)

  // Whether the record fits: no more instances than the structure's capacity. A record that has none is refused (the stream says it is on and asks for nothing: a bug of its builder).
  core::Status check(const RayTracingFrame& frame) const;

  // Fills unit `unit`'s instance buffer and info table from `frame` and records the build of its top-level structure into `cl` (outside a render pass), in a scope named `kRtTlasScopeName`. The caller has made sure
  // the GPU is done with the unit's last frame and that `frame` passed `check`. Returns how many instances it made.
  RtInstanceFill record(rhi::CommandList& cl, const RayTracingFrame& frame, unsigned unit);

  // What a pass that traces reads (the debug pass): the unit's descriptor set (`rt_layout.h`) and the scene's buffers, which the caller's pass declares with `use` before it reads them (a draw leaves them in a vertex state).
  rhi::DescriptorSet& set(unsigned unit);
  // RT lighting (L2b): the course's baked light and the materials' albedo factors, for the reflection rays that hit the course (`RT_SLOT_LIGHT`, `RT_SLOT_FACTORS` of every unit's set). The caller keeps both buffers alive
  // as long as the frames that may read them.
  // `tunnel` (RT_SLOT_TUNNEL): the vertices' tunnel weights, one float a vertex, `vertices` of them.
  void setCourseLight(rhi::Buffer& stream, std::uint32_t streamBytes, rhi::Buffer& factors, std::uint32_t materials, rhi::Buffer& tunnel, std::uint32_t vertices);
  // RT lighting L3 (docs/status/rt/l3.md): what the objects' probe pass and shading read: the bake's lamp grid and albedo (kept by the caller as long as the frames that may read them) and the probe ray table; makes each
  // unit's probe buffer (one probe, `RT_PROBE_BYTES`, per transform of a frame, `maxProbes` of them) and its list of the transforms to probe.
  struct RtObjectLightInput {
    rhi::Buffer *lampCells = nullptr, *lampIndex = nullptr, *lampData = nullptr, *albedo = nullptr;
    std::uint32_t lampCellCount = 1, lampIndexCount = 1, lampCount = 1, materials = 1;
    std::span<const float> probeTable;
    std::uint32_t maxProbes = 1;
  };
  void setObjectLight(const RtObjectLightInput& in);
  rhi::Buffer& probes(unsigned unit);      // the unit's probes (written by the probe pass)
  rhi::Buffer& probeList(unsigned unit);   // the unit's list of the transforms to probe (an upload buffer: 32-bit indices)
  rhi::Buffer& vertices();
  rhi::Buffer& indices();

  // Every GPU object it holds goes to the device's retire queue, after `afterFence`: for the owner that replaces it under frames in flight. It is empty afterwards.
  void retire(rhi::Device& device, std::uint64_t afterFence);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::render
