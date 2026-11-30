#pragma once
// The draw selection's hash, value by value (core/value_hash.h), for the tests and the replay's per-tick check beside the camera's. A member added to `DrawSelection` stops
// the build here until it is mixed.
#include <cstdint>

#include "core/value_hash.h"
#include "sim/draw_select.h"

namespace kamata::sim {

inline std::uint64_t hashDrawSelection(const DrawSelection& s) {
  const auto& [blocks, handed, lit, light, cars, reflection, fog, viewer, refreshesViewer, posed, handedOrder, listSection, listOctant, listDetail] = s;
  static_cast<void>(listSection), static_cast<void>(listOctant), static_cast<void>(listDetail);   // derived from the camera and the viewer: not mixed
  const auto& [count, nearCount, ids] = blocks;
  std::uint64_t h = core::kFnvOffset;
  h = core::mixValue(h, count);
  h = core::mixValue(h, nearCount);
  for (std::uint32_t i = 0; i < count; ++i) h = core::mixValue(h, ids[i]);
  for (const bool car : handed) h = core::mixValue(h, car);
  for (std::size_t i = 0; i < lit.size(); ++i) {
    h = core::mixValue(h, lit[i]);
    if (!lit[i]) continue;
    for (const core::Mat4* m : {&light[i].directions, &light[i].colours})
      for (const core::Vec4& row : m->row) {
        h = core::mixValue(h, row.x);
        h = core::mixValue(h, row.y);
        h = core::mixValue(h, row.z);
        h = core::mixValue(h, row.w);
      }
    for (const std::int32_t lane : light[i].tint) h = core::mixValue(h, lane);
  }
  for (std::size_t i = 0; i < cars.size(); ++i) {
    if (!handed[i]) continue;
    h = core::mixValue(h, cars[i].drawn);
    h = core::mixValue(h, cars[i].level);
    h = core::mixValue(h, cars[i].depth);
  }
  for (std::size_t i = 0; i < reflection.size(); ++i) {
    if (!handed[i]) continue;
    h = core::mixValue(h, reflection[i].mode);
    h = core::mixValue(h, reflection[i].fade);
    h = core::mixValue(h, reflection[i].angle);
    h = core::mixValue(h, reflection[i].heading);
    h = core::mixValue(h, reflection[i].uOffset);
    h = core::mixValue(h, reflection[i].decal);
  }
  h = core::mixValue(h, fog.nearWord);
  h = core::mixValue(h, fog.farWord);
  for (const std::int32_t lane : fog.colour) h = core::mixValue(h, lane);
  h = core::mixValue(h, viewer);
  h = core::mixValue(h, posed);
  if (!refreshesViewer) h = core::mixValue(h, refreshesViewer);   // mixed only when false (the demo's): a race's hash is what it was
  h = core::mixValue(h, handedOrder.count);
  for (std::int32_t i = 0; i < handedOrder.count; ++i) h = core::mixValue(h, handedOrder.cars[static_cast<std::size_t>(i)]);
  return h;
}

}  // namespace kamata::sim
