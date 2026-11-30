#pragma once
// The frame's instances as the top-level structure reads them (K9 RT1): the record's instances (`RayTracingFrame`, the scene's facts) turned into 64-byte instance records and the info table, in the record's order,
// then padded with mask-0 instances up to the structure's fixed capacity (a top-level structure's instance count is fixed when it is made). No device call: the list is filled into memory the caller gives.
#include <cstdint>
#include <span>

#include "render/frontend/rt_frame.h"
#include "rhi/gpu.h"

namespace kamata::render {

// An instance's row of the info table (`RtInfoGpu`, rt_layout.h).
struct RtInstanceInfo {
  std::uint32_t kind = 0, object = 0, part = 0, firstRow = 0;
};
static_assert(sizeof(RtInstanceInfo) == 16);

struct RtInstanceFill {
  std::uint32_t used = 0;      // instances made from the record
  std::uint32_t dropped = 0;   // record instances whose variant has no geometry (a part of nothing): not instances
};

// Fills `instances` and `info` (both `capacity` long) from `frame`: instance i of the record that has geometry becomes the next entry, with the game's row matrix as the 3 x 4 column-vector transform, the instance id
// the variant's first row, the mask `rtMaskOf(kind)` and the address of the variant's bottom-level structure (`structureAddress`, by structure); the rest is padding: mask 0, the address `padding`, an empty info.
// A frame with more instances than `capacity` is a contract violation of the caller (`RayTraceScene::check` refuses it first).
RtInstanceFill fillRtInstances(const RtGeometryTable& table, std::span<const std::uint64_t> structureAddress, std::uint64_t padding, const RayTracingFrame& frame, std::span<rhi::AccelInstance> instances,
                               std::span<RtInstanceInfo> info);

// The 3 x 4 row-major column-vector matrix of the instance records from the game's row matrix (a point is a row; the translation is the fourth row).
void rtTransformOf(const core::Mat4& world, float out[12]);

}  // namespace kamata::render
