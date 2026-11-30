#pragma once
// The anti-aliasing seam's vendor implementation (K9 AA1 FSR 2, AA2 DLAA: the device's upscaler of the mode makes the difference): the scene's jittered colour, depth, motion vectors and reactive mask go to the device's FSR 2 upscaler in native mode (render
// size = output size), which writes the resolved picture into a texture this pass owns. It holds no vendor type: the work is `rhi::TemporalUpscaler`'s, made once per recorder and
// shared by every picture; this pass is one picture's part of it (its view id, its output). The decisions stay `planTaa`'s: the history is FSR 2's own, the plan's `historyValid`
// is its reset.
#include <array>
#include <memory>

#include "render/post/anti_aliasing.h"

namespace kamata::render {

class UpscalerPass final : public AntiAliasingPass {
 public:
  // Registers a view of its own (a key no other pass has had) in `upscaler` (the device's, outliving the pass) for the targets' size and makes the output (RGBA16F, like the own
  // TAA's). The vendor context is made by the first `record`, so a pass that never draws holds none, and the destructor gives the view back. Throws rhi::Error when the upscaler
  // refuses the size or the scene targets are not what they claim.
  UpscalerPass(rhi::Device& device, const SceneTargets& targets, rhi::TemporalUpscaler& upscaler);
  ~UpscalerPass() override;

  // Appends FSR 2's passes for `frame` to `cl` inside the `anti_aliasing` GPU scope. Fails, touching nothing, for a plan made for another size.
  core::Status record(rhi::CommandList& cl, const TemporalFrame& frame) override;
  // Makes the view's vendor context now (a reset resolve of the pass's own targets into its own output, flagged `UpscaleInputs::warmUp`: no picture's frame slot) unless it has one. Latches a failure like `record`.
  void warm(rhi::CommandList& cl) override;
  bool coldContext() const override;
  std::shared_ptr<rhi::Texture> resolved(const TaaPlan& plan) const override;
  std::array<std::shared_ptr<rhi::Texture>, 2> pictures() const override;   // the one output, twice
  bool failed() const override;
  const std::string& failureNote() const override;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::render
