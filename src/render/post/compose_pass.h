#pragma once
// The last pass of a frame (docs/behaviour/render-post.md 4): a finished picture clamped to the display's range with the HUD over it, drawn into a target of the
// caller's (the swapchain's buffer, or an offscreen RGBA8 texture for `--shot` and the tests). The pictures it may be asked to compose (the temporal resolve's two
// history textures, or whatever a later upscaler writes) and the HUD are fixed at construction.
#include <array>
#include <memory>

#include "core/status.h"
#include "rhi/gpu.h"

namespace kamata::render {

class ComposePass {
 public:
  // `pictures` are the two RGBA16F textures a picture can be in and `hud` the HUD target (RGBA8), all of the same size. Throws rhi::Error for a device failure or
  // for textures that are not what they claim.
  ComposePass(rhi::Device& device, const std::array<std::shared_ptr<rhi::Texture>, 2>& pictures, std::shared_ptr<rhi::Texture> hud);
  ~ComposePass();
  ComposePass(const ComposePass&) = delete;
  ComposePass& operator=(const ComposePass&) = delete;

  // Appends the pass to `cl` (open, the caller's): `picture` is one of the two this pass was made with (the texture `TaaPass::resolved` names), `target` an RGBA8
  // texture of the pictures' size. The HUD target must have been drawn into this frame (`hudPass`). Fails, touching nothing, for a picture that is not one of
  // the two or a target of another format or size.
  core::Status record(rhi::CommandList& cl, const rhi::Texture& picture, rhi::Texture& target);
  // The same for a picture that is a part of the target (K6 H1a, the split screen: each view is its own picture, here at (`x`, `y`) of the target): only that part is written, the rest of the target is left as it is.
  // The pictures are the size of the part; the part must lie inside the target.
  // `mirrored`: the picture is put left to right reversed (the rear mirror's view; the HUD is not).
  core::Status record(rhi::CommandList& cl, const rhi::Texture& picture, rhi::Texture& target, std::uint32_t x, std::uint32_t y, bool mirrored = false);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::render
