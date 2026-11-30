#include "render/raytrace/rt_instance_list.h"

#include <cstring>

#include "core/contract.h"

namespace kamata::render {

void rtTransformOf(const core::Mat4& m, float out[12]) {
  // out row r holds the matrix's column r: (m.row[0].c, m.row[1].c, m.row[2].c, m.row[3].c)
  const float columns[3][4] = {{m.row[0].x, m.row[1].x, m.row[2].x, m.row[3].x}, {m.row[0].y, m.row[1].y, m.row[2].y, m.row[3].y}, {m.row[0].z, m.row[1].z, m.row[2].z, m.row[3].z}};
  std::memcpy(out, columns, sizeof columns);
}

RtInstanceFill fillRtInstances(const RtGeometryTable& table, std::span<const std::uint64_t> structureAddress, std::uint64_t padding, const RayTracingFrame& frame, std::span<rhi::AccelInstance> instances,
                               std::span<RtInstanceInfo> info) {
  if (instances.size() != info.size()) core::contractViolation("the instance list and its info table are of one size");
  RtInstanceFill fill;
  for (const RtInstance& instance : frame.instances) {
    const std::optional<std::uint32_t> variant = table.variantOf(instance.kind, instance.object, instance.part, instance.level);
    if (!variant) {
      ++fill.dropped;
      continue;
    }
    if (fill.used >= instances.size()) core::contractViolation("a frame has more ray-tracing instances than the structure's capacity");
    const RtVariant& v = table.variants[*variant];
    rhi::AccelInstance& out = instances[fill.used];
    out = {};
    rtTransformOf(instance.world, out.transform);
    out.idAndMask = (v.firstRow & 0xFFFFFFu) | (std::uint32_t{rtMaskOf(instance.kind)} << 24);
    out.blas = structureAddress[v.structure];
    // RT3: a mirror ray must be able to skip the object it comes from, so a car's and a scenery part's triangles are candidates the shader looks at instead of hits the hardware commits (the instance flag
    // FORCE_NON_OPAQUE, bit 3 of the flags byte). Only the reflection query looks: the shadow, light and check queries force opaque, so they never see a candidate (review S4). Only when the frame has reflections.
    if (frame.reflections && (instance.kind == RtKind::Car || instance.kind == RtKind::Scenery)) out.hitGroupAndFlags = 0x08000000u;
    info[fill.used] = {static_cast<std::uint32_t>(instance.kind), instance.object | (std::uint32_t{instance.unique} << 16), instance.part, v.firstRow};
    ++fill.used;
  }
  for (std::size_t i = fill.used; i < instances.size(); ++i) {   // mask 0: no ray sees it; a valid address and the identity keep the structure well formed
    instances[i] = {};
    instances[i].transform[0] = instances[i].transform[5] = instances[i].transform[10] = 1.0f;
    instances[i].blas = padding;
    info[i] = {};
  }
  return fill;
}

}  // namespace kamata::render
