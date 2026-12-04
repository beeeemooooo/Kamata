#include "render/raytrace/ray_trace_scene.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <string>

#include "core/contract.h"
#include "render/frontend/rt_lighting_values.h"
#include "render/frontend/scene_vertex.h"
#include "render/raytrace/rt_layout.h"
#include "rhi/error.h"

namespace kamata::render {

namespace {

static_assert(sizeof(SceneVertex) == RT_VERTEX_BYTES, "the debug shader and the geometry ranges read the scene's vertex as 60 bytes");

constexpr std::uint64_t kAllocationGranule = 64 * 1024;   // a committed buffer is a multiple of this: a structure that compacts below it gains nothing

[[noreturn]] void refuse(const std::string& what) { rhi::fail(rhi::kLimitExceeded, what.c_str(), __FILE__, __LINE__); }

std::uint64_t granules(std::uint64_t bytes) { return (bytes + kAllocationGranule - 1) / kAllocationGranule * kAllocationGranule; }

// The row of the geometry table a hit reads (`RtRowGpu`).
struct RowGpu {
  std::int32_t baseVertex;
  std::uint32_t firstIndex;
  std::uint32_t material;
  std::uint32_t mesh;   // the mesh id in the low 24 bits, the item's table type (RT3: the tint of a hit) in the high 8
};
static_assert(sizeof(RowGpu) == RT_ROW_BYTES);

// An instance's shading (`RtShadeGpu`, RT3): the index of its lit constants in the frame's table and its table colours.
struct ShadeGpu {
  std::uint32_t lit;
  std::uint32_t padding[3];
  float tint[kRtTintCount][4];
};
static_assert(sizeof(ShadeGpu) == RT_SHADE_BYTES);

// What one frame unit owns: the instance records and info the frame fills, the top-level structure over them and the descriptor set a tracing pass reads.
struct Unit {
  std::shared_ptr<rhi::Buffer> instances, info, lights, shade, materialMap, probes, probeList;
  std::shared_ptr<rhi::AccelStruct> tlas;
  std::shared_ptr<rhi::DescriptorSet> set;
};

}  // namespace

struct RayTraceScene::Impl {
  Impl(rhi::Device& d, RtGeometryTable t, RtSceneBuffers b) : device(d), table(std::move(t)), scene(std::move(b)) {}

  rhi::Device& device;
  RtGeometryTable table;
  RtSceneBuffers scene;
  std::vector<std::shared_ptr<rhi::AccelStruct>> blas;   // by structure
  std::vector<std::uint64_t> address;                    // by structure
  std::shared_ptr<rhi::Buffer> rows, probeTable;
  std::uint32_t materialCount = 1;   // the materials a row names (the length of the animated map)
  std::vector<Unit> units;
  RtBuildStats stats;

  // The staged build (`step`): idle, recording builds in slices, waiting for the last build to be done on the GPU, done.
  enum class Stage { Idle, Building, Sizing, Done } stage = Stage::Idle;
  unsigned wantedUnits = 0;
  bool begun = false;
  std::size_t nextBuild = 0;
  std::uint64_t lastFence = 0, compactFence = 0;   // the last build list's, the compaction's (0: none)
  std::shared_ptr<rhi::TimestampSet> stamps, compactStamps;

  void makeStructures();
  bool step(double budgetMs);
  void compactStructures();
  void makeUnits();
  void makeRows();
  void makeUnit(Unit& unit);
  void fillShading(Unit& unit, const RayTracingFrame& frame);
};

void RayTraceScene::Impl::makeStructures() {
  for (const RtStructure& structure : table.structures) {
    std::vector<rhi::TriangleGeometry> geometries;
    for (const RtGeometry& g : structure.geometries) {
      const auto mesh = static_cast<std::size_t>(g.mesh);
      if (mesh >= scene.meshes.size()) refuse("a ray-tracing geometry names mesh " + std::to_string(mesh) + ", which the scene's buffers do not hold");
      const RtMeshPlace& at = scene.meshes[mesh];
      rhi::TriangleGeometry t{};
      t.vertices = scene.vertices.get();
      t.vertexCount = g.vertexCount;
      t.vertexStride = sizeof(SceneVertex);
      t.indices = scene.indices.get();
      t.indexCount = g.indexCount;
      t.vertexOffset = static_cast<std::uint64_t>(at.baseVertex) * sizeof(SceneVertex);
      t.indexOffset = (static_cast<std::uint64_t>(at.firstIndex) + g.firstIndex) * sizeof(std::uint32_t);
      t.opaque = g.opaque;
      geometries.push_back(t);
      stats.triangles += g.indexCount / 3;
    }
    blas.push_back(device.createBlas({geometries.data(), static_cast<std::uint32_t>(geometries.size()), false, true}));
    stats.geometries += geometries.size();
    stats.prebuildBytes += blas.back()->bytes();
    stats.scratchBytes += blas.back()->scratchBytes();
  }
  stats.structures = blas.size();
}

// One step of the staged build (see the header): a slice of the structures' builds recorded and submitted with no wait, then, once the GPU has passed the last build, the compaction (submitted with no wait too) and the
// frame units. The slice is as many structures as take `budgetMs` of this thread's time to record (at least one). Returns whether the scene is finished.
bool RayTraceScene::Impl::step(double budgetMs) {
  using Clock = std::chrono::steady_clock;
  if (stage == Stage::Idle) {
    stamps = device.createTimestamps(2);
    stage = Stage::Building;
  }
  if (stage == Stage::Building) {
    rhi::CommandList* cl = device.begin();
    if (nextBuild == 0) cl->timestamp(stamps.get(), 0);
    cl->use(scene.vertices.get(), rhi::UseVertex | rhi::UseNonPixelRead);   // (a read that combines with the draws' state: the buffers stay what a draw needs)
    cl->use(scene.indices.get(), rhi::UseIndex | rhi::UseNonPixelRead);
    const std::size_t first = nextBuild;
    const Clock::time_point start = Clock::now();
    do {
      cl->buildAccel(blas[nextBuild].get());
      ++nextBuild;
    } while (nextBuild < blas.size() && std::chrono::duration<double, std::milli>(Clock::now() - start).count() < budgetMs);
    for (std::size_t i = first; i < nextBuild; ++i) {
      cl->accelBarrier(blas[i].get());
      cl->queryCompactedSize(blas[i].get());
    }
    if (nextBuild == blas.size()) {
      cl->timestamp(stamps.get(), 1);
      cl->resolveTimestamps(stamps.get(), 0, 2);
      stage = Stage::Sizing;
    }
    lastFence = device.submit(cl);
    return false;
  }
  if (stage == Stage::Sizing) {
    if (device.completed() < lastFence) return false;   // (the sizes are read back when the last build is done)
    std::uint64_t t[2];
    device.readTimestamps(*stamps, 0, 2, t);
    stats.buildGpuMs = static_cast<double>(t[1] - t[0]) * 1000.0 / static_cast<double>(device.caps().timestampFrequency);
    compactStructures();
    makeUnits();
    stage = Stage::Done;
  }
  return true;
}

// A list that copies each structure that gains a granule by it into a structure of its compacted size (a small one stays as it is); submitted with no wait (the queue orders it before every later list, which is the
// first that reads a structure), and the uncompacted ones go to the device's retire queue for after it.
void RayTraceScene::Impl::compactStructures() {
  std::vector<std::shared_ptr<rhi::AccelStruct>> sources, targets;
  std::vector<std::size_t> which;
  for (std::size_t i = 0; i < blas.size(); ++i) {
    const std::uint64_t compacted = blas[i]->compactedBytes();
    if (compacted == 0 || granules(compacted) >= granules(blas[i]->bytes())) continue;
    sources.push_back(blas[i]);
    targets.push_back(device.createCompactedBlas(*blas[i]));
    which.push_back(i);
  }
  if (!which.empty()) {
    compactStamps = device.createTimestamps(2);
    rhi::CommandList* cl = device.begin();
    cl->timestamp(compactStamps.get(), 0);
    for (std::size_t k = 0; k < which.size(); ++k) {
      cl->compactAccel(targets[k].get(), sources[k].get());
      cl->accelBarrier(targets[k].get());
    }
    cl->timestamp(compactStamps.get(), 1);
    cl->resolveTimestamps(compactStamps.get(), 0, 2);
    compactFence = device.submit(cl);
    for (std::size_t k = 0; k < which.size(); ++k) {
      blas[which[k]] = targets[k];
      device.retire(sources[k], compactFence);
    }
  }
  stats.compacted = which.size();
  for (const auto& b : blas) {
    stats.finalBytes += b->bytes();
    address.push_back(b->gpuAddress());
  }
}

void RayTraceScene::Impl::makeUnits() {
  units.resize(std::max(wantedUnits, 1u));
  for (Unit& unit : units) makeUnit(unit);
}

void RayTraceScene::Impl::makeRows() {
  std::vector<RowGpu> data;
  for (const RtRow& row : table.rows) {
    materialCount = std::max(materialCount, static_cast<std::uint32_t>(row.material) + 1);
    const RtMeshPlace& at = scene.meshes[static_cast<std::size_t>(row.mesh)];
    data.push_back({at.baseVertex, at.firstIndex + row.firstIndex, static_cast<std::uint32_t>(row.material), static_cast<std::uint32_t>(row.mesh) | (std::uint32_t{row.tableType} << 24)});
  }
  rhi::BufferDesc d;
  d.bytes = std::max<std::uint64_t>(data.size() * sizeof(RowGpu), sizeof(RowGpu));
  d.mem = rhi::Memory::Upload;
  d.stride = sizeof(RowGpu);
  d.name = "rt rows";
  rows = device.createBuffer(d, data.data(), data.size() * sizeof(RowGpu));
  stats.tablesBytes = d.bytes;
}

void RayTraceScene::Impl::makeUnit(Unit& unit) {
  const std::uint32_t capacity = table.maxInstances;
  rhi::BufferDesc instances;
  instances.bytes = std::uint64_t{capacity} * sizeof(rhi::AccelInstance);
  instances.mem = rhi::Memory::Upload;
  instances.name = "rt instances";
  unit.instances = device.createBuffer(instances);
  rhi::BufferDesc infoDesc;
  infoDesc.bytes = std::uint64_t{capacity} * sizeof(RtInstanceInfo);
  infoDesc.mem = rhi::Memory::Upload;
  infoDesc.stride = sizeof(RtInstanceInfo);
  infoDesc.name = "rt instance info";
  unit.info = device.createBuffer(infoDesc);
  rhi::BufferDesc lightsDesc;
  lightsDesc.bytes = std::uint64_t{kRtMaxCarLights} * sizeof(RtLight);
  lightsDesc.mem = rhi::Memory::Upload;
  lightsDesc.stride = sizeof(RtLight);
  lightsDesc.name = "rt lights";
  unit.lights = device.createBuffer(lightsDesc);
  rhi::BufferDesc shadeDesc;
  shadeDesc.bytes = std::uint64_t{capacity} * sizeof(ShadeGpu);
  shadeDesc.mem = rhi::Memory::Upload;
  shadeDesc.stride = sizeof(ShadeGpu);
  shadeDesc.name = "rt instance shading";
  unit.shade = device.createBuffer(shadeDesc);
  rhi::BufferDesc mapDesc;
  mapDesc.bytes = std::uint64_t{materialCount} * 4;
  mapDesc.mem = rhi::Memory::Upload;
  mapDesc.stride = 4;
  mapDesc.name = "rt animated materials";
  unit.materialMap = device.createBuffer(mapDesc);
  std::vector<rhi::AccelStruct*> refs;
  for (const auto& b : blas) refs.push_back(b.get());
  unit.tlas = device.createTlas({unit.instances.get(), capacity, false, refs.data(), static_cast<std::uint32_t>(refs.size())});
  unit.set = device.createDescriptorSet(RT_SET_SIZE, "ray tracing");
  unit.set->setAccel(RT_SLOT_TLAS, unit.tlas.get());
  unit.set->setBuffer(RT_SLOT_VERTICES, scene.vertices.get(), static_cast<std::uint32_t>(scene.vertices->bytes() / 4), 0);
  unit.set->setBuffer(RT_SLOT_INDICES, scene.indices.get(), static_cast<std::uint32_t>(scene.indices->bytes() / 4), 0);
  unit.set->setBuffer(RT_SLOT_ROWS, rows.get(), static_cast<std::uint32_t>(std::max<std::size_t>(table.rows.size(), 1)), sizeof(RowGpu));
  unit.set->setBuffer(RT_SLOT_INFO, unit.info.get(), capacity, sizeof(RtInstanceInfo));
  unit.set->setBuffer(RT_SLOT_LIGHTS, unit.lights.get(), kRtMaxCarLights, sizeof(RtLight));
  unit.set->setBuffer(RT_SLOT_SHADE, unit.shade.get(), capacity, sizeof(ShadeGpu));
  unit.set->setBuffer(RT_SLOT_MATERIAL_MAP, unit.materialMap.get(), materialCount, 4);
  unit.set->setBuffer(RT_SLOT_LIGHT, nullptr, 1, 0);      // (RT lighting: set by `setCourseLight` after the bake; null reads zero)
  unit.set->setBuffer(RT_SLOT_FACTORS, nullptr, 1, 4);
  unit.set->setBuffer(RT_SLOT_TUNNEL, nullptr, 1, 4);
  for (const std::uint32_t slot : {RT_SLOT_LAMP_CELLS, RT_SLOT_LAMP_INDEX, RT_SLOT_LAMP_DATA, RT_SLOT_BOUNCE_ALBEDO, RT_SLOT_PROBE_TABLE, RT_SLOT_PROBES, RT_SLOT_PROBE_LIST}) unit.set->setBuffer(slot, nullptr, 1, 4);   // (RT lighting L3: set by `setObjectLight`)
  unit.set->setBuffer(RT_SLOT_PROBES_UAV, nullptr, 1, 4, true);
  stats.tablesBytes += shadeDesc.bytes + mapDesc.bytes;
  stats.tablesBytes += lightsDesc.bytes;
  stats.tablesBytes += instances.bytes + infoDesc.bytes;
}

// The part of the work that is not the GPU's queue (see the header's "Threading"): sizing and allocating the structures (`createBlas`: the device's free-threaded calls and the scene buffers' immutable addresses) and the
// geometry rows (an upload buffer).
RayTraceScene::RayTraceScene(PrepareOnly, rhi::Device& device, RtGeometryTable table, RtSceneBuffers buffers) : impl_(std::make_unique<Impl>(device, std::move(table), std::move(buffers))) {
  Impl& m = *impl_;
  if (!device.caps().rayQuery) refuse("ray tracing is on and the adapter has no inline ray queries");
  if (m.table.structures.empty() || m.table.maxInstances == 0) refuse("ray tracing is on and the scene has nothing to trace");
  if (m.table.rows.size() > 0xFFFFFFu) refuse("the ray-traced world has " + std::to_string(m.table.rows.size()) + " geometry rows, over the 2^24 an instance id holds");
  m.makeStructures();
  m.makeRows();
}

RayTraceScene::RayTraceScene(rhi::Device& device, RtGeometryTable table, RtSceneBuffers buffers, unsigned units) : RayTraceScene(PrepareOnly{}, device, std::move(table), std::move(buffers)) { finish(units); }

void RayTraceScene::beginFinish(unsigned units) {
  Impl& m = *impl_;
  if (m.stage != Impl::Stage::Idle) core::contractViolation("RayTraceScene::beginFinish is called twice");
  m.wantedUnits = units;
  m.stage = Impl::Stage::Idle;
  m.begun = true;
}

bool RayTraceScene::stepFinish(double budgetMs) {
  Impl& m = *impl_;
  if (!m.begun) core::contractViolation("RayTraceScene::stepFinish before beginFinish");
  return m.step(budgetMs);
}

bool RayTraceScene::finished() const { return impl_->stage == Impl::Stage::Done; }
std::uint64_t RayTraceScene::lastSubmitted() const { return std::max(impl_->lastFence, impl_->compactFence); }

// The whole of it at once, waiting: a slice of everything, the wait for it, then the compaction and the units (and, to say what they cost, the wait for the compaction).
void RayTraceScene::finish(unsigned units) {
  Impl& m = *impl_;
  if (m.stage == Impl::Stage::Done) return;   // a staged build that reached its end: nothing to wait for (the swap tick never waits; the compaction's own time is not read)
  if (!m.begun) beginFinish(units);
  while (!m.step(1e9)) m.device.wait(m.lastFence);
  if (m.compactFence != 0) {
    m.device.wait(m.compactFence);
    std::uint64_t t[2];
    m.device.readTimestamps(*m.compactStamps, 0, 2, t);
    m.stats.compactGpuMs = static_cast<double>(t[1] - t[0]) * 1000.0 / static_cast<double>(m.device.caps().timestampFrequency);
  }
}

RayTraceScene::~RayTraceScene() = default;

const RtBuildStats& RayTraceScene::stats() const { return impl_->stats; }
unsigned RayTraceScene::units() const { return static_cast<unsigned>(impl_->units.size()); }
std::uint32_t RayTraceScene::capacity() const { return impl_->table.maxInstances; }

core::Status RayTraceScene::check(const RayTracingFrame& frame) const {
  if (frame.instances.empty()) return core::failed("the stream asks for ray tracing and holds no instance");
  if (frame.lights.size() > kRtMaxCarLights) return core::failed("the stream has " + std::to_string(frame.lights.size()) + " ray-tracing lights, over the " + std::to_string(kRtMaxCarLights) + " a frame holds");
  if (frame.instances.size() > impl_->table.maxInstances) {
    return core::failed("the stream has " + std::to_string(frame.instances.size()) + " ray-tracing instances, over the " + std::to_string(impl_->table.maxInstances) + " the scene's structure holds");
  }
  for (const RtInstance& instance : frame.instances) {   // an instance with no geometry would be dropped by the fill: it is the stream's mistake, said here with its key
    if (!impl_->table.variantOf(instance.kind, instance.object, instance.part, instance.level)) {
      return core::failed("a ray-tracing instance (kind " + std::to_string(static_cast<unsigned>(instance.kind)) + ", object " + std::to_string(instance.object) + ", part " + std::to_string(instance.part) + ", level " +
                          std::to_string(instance.level) + ") has no geometry in the scene's ray-traced world");
    }
  }
  return core::done();
}

// RT3: each instance's lit constants and table colours (in the record's order, as the info table), and the animated materials' map: every material to itself, the frame's animated bases to what the frame draws them as.
void RayTraceScene::Impl::fillShading(Unit& u, const RayTracingFrame& frame) {
  auto* shade = reinterpret_cast<ShadeGpu*>(u.shade->mapped());
  for (std::size_t i = 0; i < frame.instances.size(); ++i) {
    const RtInstance& instance = frame.instances[i];
    shade[i].lit = instance.lit;
    for (std::size_t t = 0; t < kRtTintCount; ++t) {
      shade[i].tint[t][0] = instance.tints[t].x;
      shade[i].tint[t][1] = instance.tints[t].y;
      shade[i].tint[t][2] = instance.tints[t].z;
      shade[i].tint[t][3] = instance.tints[t].w;
    }
  }
  auto* map = reinterpret_cast<std::uint32_t*>(u.materialMap->mapped());
  for (std::uint32_t i = 0; i < materialCount; ++i) map[i] = i;
  for (const auto& [base, chosen] : frame.animatedMaterials) {
    if (base < materialCount) map[base] = chosen;
  }
}

RtInstanceFill RayTraceScene::record(rhi::CommandList& cl, const RayTracingFrame& frame, unsigned unit) {
  Impl& m = *impl_;
  Unit& u = m.units[unit];
  const std::uint32_t capacity = m.table.maxInstances;
  const RtInstanceFill fill = fillRtInstances(m.table, m.address, m.address.front(), frame, {reinterpret_cast<rhi::AccelInstance*>(u.instances->mapped()), capacity},
                                              {reinterpret_cast<RtInstanceInfo*>(u.info->mapped()), capacity});
  if (fill.dropped != 0 || fill.used != frame.instances.size()) core::contractViolation("a ray-tracing record that passed `check` has an instance with no geometry");
  const std::size_t lights = std::min<std::size_t>(frame.lights.size(), kRtMaxCarLights);   // (the frame builder's cap; `check` refuses more)
  if (lights != 0) std::memcpy(u.lights->mapped(), frame.lights.data(), lights * sizeof(RtLight));
  if (frame.reflections) m.fillShading(u, frame);
  cl.beginScope(kRtTlasScopeName);
  cl.buildAccel(u.tlas.get());
  cl.accelBarrier(u.tlas.get());
  cl.endScope();
  return fill;
}

void RayTraceScene::setCourseLight(rhi::Buffer& stream, std::uint32_t streamBytes, rhi::Buffer& factors, std::uint32_t materials, rhi::Buffer& tunnel, std::uint32_t vertices) {
  for (Unit& u : impl_->units) {
    u.set->setBuffer(RT_SLOT_TUNNEL, &tunnel, std::max(vertices, 1u), 4);
    u.set->setBuffer(RT_SLOT_LIGHT, &stream, streamBytes / 4, 0);
    u.set->setBuffer(RT_SLOT_FACTORS, &factors, std::max(materials, 1u), 4);
  }
}

void RayTraceScene::setObjectLight(const RtObjectLightInput& in) {
  Impl& m = *impl_;
  if (m.probeTable) core::contractViolation("RayTraceScene::setObjectLight is called twice: the first call's buffers may still be read by frames in flight");
  rhi::BufferDesc table;
  table.bytes = std::max<std::uint64_t>(in.probeTable.size() * 4, 16);
  table.mem = rhi::Memory::Upload;
  table.stride = 16;
  table.name = "rt probe table";
  m.probeTable = m.device.createBuffer(table, in.probeTable.data(), in.probeTable.size() * 4);
  const std::uint32_t maxProbes = std::max(in.maxProbes, 1u);
  for (Unit& u : m.units) {
    rhi::BufferDesc probes;
    probes.bytes = std::uint64_t{maxProbes} * RT_PROBE_BYTES;
    probes.mem = rhi::Memory::Gpu;
    probes.usage = rhi::UseShaderWrite | rhi::UseShaderRead;
    probes.stride = RT_PROBE_BYTES;
    probes.name = "rt object probes";
    u.probes = m.device.createBuffer(probes);
    rhi::BufferDesc list;
    list.bytes = std::uint64_t{maxProbes} * 4;
    list.mem = rhi::Memory::Upload;
    list.stride = 4;
    list.name = "rt probe list";
    u.probeList = m.device.createBuffer(list);
    u.set->setBuffer(RT_SLOT_LAMP_CELLS, in.lampCells, in.lampCellCount, 4);
    u.set->setBuffer(RT_SLOT_LAMP_INDEX, in.lampIndex, in.lampIndexCount, 4);
    u.set->setBuffer(RT_SLOT_LAMP_DATA, in.lampData, in.lampCount * 2, 16);
    u.set->setBuffer(RT_SLOT_BOUNCE_ALBEDO, in.albedo, std::max(in.materials, 1u), 16);
    u.set->setBuffer(RT_SLOT_PROBE_TABLE, m.probeTable.get(), static_cast<std::uint32_t>(std::max<std::size_t>(in.probeTable.size() / 4, 1)), 16);
    u.set->setBuffer(RT_SLOT_PROBES, u.probes.get(), maxProbes, RT_PROBE_BYTES);
    u.set->setBuffer(RT_SLOT_PROBES_UAV, u.probes.get(), maxProbes, RT_PROBE_BYTES, true);
    u.set->setBuffer(RT_SLOT_PROBE_LIST, u.probeList.get(), maxProbes, 4);
  }
}

rhi::Buffer& RayTraceScene::probes(unsigned unit) { return *impl_->units[unit].probes; }
rhi::Buffer& RayTraceScene::probeList(unsigned unit) { return *impl_->units[unit].probeList; }

rhi::DescriptorSet& RayTraceScene::set(unsigned unit) { return *impl_->units[unit].set; }
rhi::Buffer& RayTraceScene::vertices() { return *impl_->scene.vertices; }
rhi::Buffer& RayTraceScene::indices() { return *impl_->scene.indices; }

void RayTraceScene::retire(rhi::Device& device, std::uint64_t afterFence) {
  Impl& m = *impl_;
  const auto give = [&](std::shared_ptr<rhi::Object> object) {
    if (object) device.retire(std::move(object), afterFence);
  };
  for (Unit& u : m.units) {
    give(u.set);
    give(u.tlas);
    give(u.instances);
    give(u.info);
    give(u.lights);
    give(u.shade);
    give(u.materialMap);
    give(u.probes);
    give(u.probeList);
  }
  give(m.probeTable);
  for (auto& b : m.blas) give(std::move(b));
  give(m.rows);
  give(std::move(m.stamps));   // (a build list that is still running resolves into them)
  give(std::move(m.compactStamps));
  m.units.clear();
  m.blas.clear();
  m.rows = nullptr;
}

}  // namespace kamata::render
