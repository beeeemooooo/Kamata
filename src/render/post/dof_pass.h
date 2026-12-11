#pragma once
// The depth of field of the race-start flyover and the cinematics (docs/behaviour/depth-of-field.md 4, the game's 0x240468, 0x240578, 0x240700 and 0x240A48): grades the scene colour's alpha by the depth
// (the mask), then, once for each round trip, averages the picture onto the original's grid (dof_grid.h), blurs that by the original's kernel and blends it, read back at the picture's size, over the picture
// by the mask. It runs after the executor and before the fades and the temporal resolve; the HUD is not in the scene colour, so it is never blurred. The pass owns the two grid pictures.
#include <memory>

#include "core/status.h"
#include "render/frontend/command_stream.h"
#include "render/targets/scene_targets.h"
#include "rhi/gpu.h"

namespace kamata::render {

class DofPass {
 public:
  // Throws rhi::Error for a device failure or targets that are not the scene's.
  DofPass(rhi::Device& device, const SceneTargets& targets);
  ~DofPass();
  DofPass(const DofPass&) = delete;
  DofPass& operator=(const DofPass&) = delete;

  // Appends the passes to `cl` (open, the caller's); nothing is recorded for no round trips. The scene colour is left a render target and its alpha is one minus the mask to the power of the trips (the round trips are folded onto the grid: depth-of-field.md 4.1). Fails, touching nothing, for a record
  // with more than 7 round trips or more than 4 bands, or a depth or an alpha that is not a number.
  core::Status record(rhi::CommandList& cl, const DepthOfField& dof);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::render
