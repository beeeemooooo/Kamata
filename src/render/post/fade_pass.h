#pragma once
// The screen fades of the race-start flyover (docs/behaviour/intro.md 7, render-post.md 6): each a colour blended over the whole scene colour by its alpha, in order, after the scene's passes (and
// the depth of field) and before the temporal resolve, as the game draws its fade sprites last in the field.
#include <memory>

#include "core/status.h"
#include "render/frontend/command_stream.h"
#include "render/targets/scene_targets.h"
#include "rhi/gpu.h"

namespace kamata::render {

class FadePass {
 public:
  // Throws rhi::Error for a device failure or targets that are not the scene's.
  FadePass(rhi::Device& device, const SceneTargets& targets);
  ~FadePass();
  FadePass(const FadePass&) = delete;
  FadePass& operator=(const FadePass&) = delete;

  // Appends the fades to `cl` (open, the caller's); nothing is recorded when no fade has an alpha above 0. Fails, touching nothing, for an alpha or a colour outside 0 to 1.
  core::Status record(rhi::CommandList& cl, const ScreenFades& fades);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::render
