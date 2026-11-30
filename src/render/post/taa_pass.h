#pragma once
// The temporal resolve on the GPU (docs/behaviour/render-post.md 3): one full-screen pass that reads the frame's scene targets and the last resolved
// picture and writes the next one. It owns the two history textures. The decisions (which texture to read, whether the history may be used) are `planTaa`'s,
// made by the caller, who holds the `TaaHistory`; the pass records exactly the plan it is given, so the constants the GPU reads are the constants that were
// hashed. Like the executor it records into a command list the caller owns, and what it reads is fixed at construction: a change of render size is a new pass.
#include <array>
#include <cstdint>
#include <memory>

#include "core/status.h"
#include "render/post/anti_aliasing.h"
#include "render/post/plan/taa_plan.h"
#include "render/targets/scene_targets.h"
#include "rhi/gpu.h"

namespace kamata::render {

// The own temporal anti-aliasing: the `AntiAliasing` of `AntiAliasing::Taa`.
class TaaPass final : public AntiAliasingPass {
 public:
  // Makes the history textures, the descriptor set and the pipeline. Throws rhi::Error for a device failure (a format the adapter cannot render to) or for scene
  // targets that are not what they claim (`sceneTargetsProblem`). The targets' textures are shared with the pass for its life.
  TaaPass(rhi::Device& device, const SceneTargets& targets);
  ~TaaPass() override;

  // Appends the resolve of `frame.plan` to `cl` (the other fields of the frame are for the vendor resolves: this one reads the plan alone). Fails, touching nothing, for a plan made
  // for another size, for a history texture index above 1, and for a plan that blends a history this pass has not written yet (a history carried over from another pass: start
  // from a default `TaaHistory`).
  core::Status record(rhi::CommandList& cl, const TemporalFrame& frame) override;

  // The texture `record(plan)` writes: the resolved picture (RGBA16F, display-encoded, not yet clamped), of the render size.
  std::shared_ptr<rhi::Texture> resolved(const TaaPlan& plan) const override;
  // Both history textures, for a pass that reads the picture later in the frame (`ComposePass`).
  std::array<std::shared_ptr<rhi::Texture>, 2> pictures() const override;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::render
