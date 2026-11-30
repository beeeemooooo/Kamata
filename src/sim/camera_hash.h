#pragma once
// The camera state's hash, value by value (K3 plan 3.4, core/value_hash.h): each number on its own, never the bytes of the record, whose flags leave padding. For the replay's
// per-tick check beside V3's hash of the simulation (G wires it into `--snapshot`) and for the tests. A member added to `CameraState` stops the build here until it is mixed.
#include <cstdint>

#include "core/value_hash.h"
#include "sim/camera_state.h"

namespace kamata::sim {

namespace camera_hash_detail {

inline std::uint64_t mixVec(std::uint64_t h, const core::Vec4& v) {
  h = core::mixValue(h, v.x);
  h = core::mixValue(h, v.y);
  h = core::mixValue(h, v.z);
  return core::mixValue(h, v.w);
}

}  // namespace camera_hash_detail

inline std::uint64_t hashCameraState(const CameraState& s) {
  using camera_hash_detail::mixVec;
  const auto& [mode, viewChanged, lookingBack, lookBackPose, focal, nearDistance, farDistance, angles, eye, worldToView, listener, posed, cut, hasOwnNode, ownNode, lampRefresh, depthOfField] = s;
  std::uint64_t h = core::kFnvOffset;
  h = core::mixValue(h, mode);
  h = core::mixValue(h, viewChanged);
  h = core::mixValue(h, lookingBack);
  h = core::mixValue(h, lookBackPose);
  h = core::mixValue(h, focal);
  h = core::mixValue(h, nearDistance);
  h = core::mixValue(h, farDistance);
  h = mixVec(h, angles);
  h = mixVec(h, eye);
  for (const core::Vec4& row : worldToView.row) h = mixVec(h, row);
  const auto& [position, direction, velocity] = listener;
  h = mixVec(h, position);
  h = mixVec(h, direction);
  h = mixVec(h, velocity);
  h = core::mixValue(h, posed);
  h = core::mixValue(h, cut);
  h = core::mixValue(h, hasOwnNode);
  h = core::mixValue(h, ownNode);
  h = core::mixValue(h, lampRefresh);
  const auto& [roundTrips, projectionNear, projectionFar, rect] = depthOfField;
  h = core::mixValue(core::mixValue(core::mixValue(h, roundTrips), projectionNear), projectionFar);
  for (const float edge : rect) h = core::mixValue(h, edge);
  return h;
}

}  // namespace kamata::sim
