#include "render/raytrace/rt_object_light.h"

#include <algorithm>
#include <cstring>
#include <vector>

#include "core/contract.h"
#include "render/frontend/rt_lighting_values.h"
#include "render/frontend/rt_probe_set.h"
#include "render/raytrace/rt_probe_pass.h"

namespace kamata::render {

struct RtObjectLight::Impl {
  std::shared_ptr<rhi::Buffer> lampCells, lampIndex, lampData, bounceAlbedo;
  std::unique_ptr<RtProbePass> probePass;
  RtProbeParams params;
};

RtObjectLight::RtObjectLight(rhi::Device& device, RayTraceScene& scene, const RtLightingBake& bake, std::uint32_t maxProbes) : impl_(std::make_unique<Impl>()) {
  Impl& m = *impl_;
  // The lamp grid with the exposure folded into the colours (two float4 a lamp: position and range, colour), the bounce albedo, the probe ray table and the probes' buffers.
  const auto upload = [&](std::shared_ptr<rhi::Buffer>& into, const void* data, std::size_t bytes, std::uint32_t stride, const char* name) {
    rhi::BufferDesc d;
    d.bytes = std::max<std::uint64_t>(bytes, 64);   // (a grid with no lamps still binds views of one cell, one lamp, one material)
    d.mem = rhi::Memory::Upload;
    d.stride = stride;
    d.name = name;
    into = device.createBuffer(d, data, bytes);
  };
  const RtLampGrid& grid = bake.lamps;
  std::vector<float> lamps(grid.lamps.size() * 8, 0.0f);
  for (std::size_t i = 0; i < grid.lamps.size(); ++i) {
    for (std::size_t k = 0; k < 3; ++k) {
      lamps[i * 8 + k] = grid.lamps[i].position[k];
      lamps[i * 8 + 4 + k] = grid.lamps[i].colour[k] * kRtBakeExposure;
    }
    lamps[i * 8 + 3] = kRtLampRange;
  }
  upload(m.lampCells, grid.cellStart.data(), grid.cellStart.size() * 4, 4, "rt object lamp cells");
  upload(m.lampIndex, grid.lampOfCell.data(), grid.lampOfCell.size() * 4, 4, "rt object lamp indices");
  upload(m.lampData, lamps.data(), lamps.size() * 4, 16, "rt object lamps");
  upload(m.bounceAlbedo, bake.bounceAlbedo.data(), bake.bounceAlbedo.size() * 4, 16, "rt object bounce albedo");
  const std::vector<RtProbeRay> rays = makeProbeRays(kRtProbeRays);
  const std::vector<float> table = probeTable(rays);
  RayTraceScene::RtObjectLightInput in;
  in.lampCells = m.lampCells.get();
  in.lampIndex = m.lampIndex.get();
  in.lampData = m.lampData.get();
  in.albedo = m.bounceAlbedo.get();
  in.lampCellCount = static_cast<std::uint32_t>(std::max<std::size_t>(grid.cellStart.size(), 1));
  in.lampIndexCount = static_cast<std::uint32_t>(std::max<std::size_t>(grid.lampOfCell.size(), 1));
  in.lampCount = static_cast<std::uint32_t>(std::max<std::size_t>(grid.lamps.size(), 1));
  in.materials = static_cast<std::uint32_t>(std::max<std::size_t>(bake.bounceAlbedo.size() / 4, 1));
  in.probeTable = table;
  in.maxProbes = maxProbes;
  scene.setObjectLight(in);
  for (int k = 0; k < 3; ++k) {
    m.params.sky[k] = bake.skyColour[k] * kRtBakeExposure;
    m.params.ground[k] = kRtGroundAmbient[k] * kRtBakeExposure;
    m.params.fill[k] = bake.sunOn ? kRtVerticalFill[k] * kRtBakeExposure * kRtProbeFillScale : 0.0f;
    m.params.gridOrigin[k] = grid.origin[k];
    m.params.gridDim[k] = grid.dim[k];
  }
  m.params.gridCell = grid.cell;
  m.params.lamps = static_cast<std::uint32_t>(grid.lamps.size());
  m.params.rays = static_cast<std::uint32_t>(rays.size());
  m.probePass = std::make_unique<RtProbePass>(device);
}

RtObjectLight::~RtObjectLight() = default;

void RtObjectLight::recordProbes(rhi::CommandList& cl, RayTraceScene& scene, unsigned unit, std::uint32_t transformsDescriptor, rhi::Buffer& lightStream, std::span<const std::uint32_t> transforms) {
  if (transforms.empty()) return;
  std::memcpy(scene.probeList(unit).mapped(), transforms.data(), transforms.size() * sizeof(std::uint32_t));
  impl_->probePass->record(cl, scene, unit, transformsDescriptor, lightStream, static_cast<std::uint32_t>(transforms.size()), impl_->params);
}

void RtObjectLight::retire(rhi::Device& device, std::uint64_t afterFence) {
  Impl& m = *impl_;
  for (std::shared_ptr<rhi::Buffer>* buffer : {&m.lampCells, &m.lampIndex, &m.lampData, &m.bounceAlbedo}) {
    if (*buffer) device.retire(std::move(*buffer), afterFence);
  }
}

}  // namespace kamata::render
