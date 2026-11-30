#pragma once
// A premultiplied RGBA8 picture drawn over the scene's colour (docs/behaviour/render-post.md 4a): the cinematic's pre-grade 2D layer (shot 37's rings, which the game draws into the picture before its grade) is drawn into a
// target of its own by the HUD pass and put over the scene here, before the grade. In place on the scene colour, as the fades are: colour only, the alpha (the depth of field's mask) stays.
#include <memory>

#include "core/status.h"
#include "render/targets/scene_targets.h"
#include "rhi/gpu.h"

namespace kamata::render {

class OverlayPass {
 public:
  // `overlay` is RGBA8, premultiplied, the scene's size. Throws rhi::Error for a device failure, targets that are not the scene's or an overlay that does not fit.
  OverlayPass(rhi::Device& device, const SceneTargets& targets, std::shared_ptr<rhi::Texture> overlay);
  ~OverlayPass();
  OverlayPass(const OverlayPass&) = delete;
  OverlayPass& operator=(const OverlayPass&) = delete;

  // Appends the pass to `cl` (open, the caller's): the overlay (which the caller has drawn) over the scene colour.
  core::Status record(rhi::CommandList& cl);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::render
