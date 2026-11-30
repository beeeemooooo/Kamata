#pragma once
// The pass that keeps the menus' course card trail (K8 U6, docs/status/k8/u6-course-card-trail.md; `0x27E0B8`): the game's two frame buffers that last from tick to tick, A (page 0x15E) and B (page 0x118),
// each a pair of RGBA8 pictures of the game's 640 x 448 screen times the HUD layer's whole scale (ping-pong: the tint reads one and writes the other, as the logo's feedback does), and a depth picture for B.
// Each tick (`advance`) a buffer is blended toward its tint in whole bytes and the tick's triangles are drawn over it; every frame (`bind`) hands the latest pictures to the HUD pass, whose layer shows them
// through `kBoundPicture0` (A) and `kBoundPicture1` (B). The alpha of both buffers is 1 everywhere (the composites take theirs from the quad, as the GS's TCC 0 does). Records into a command list the caller owns.
#include <array>
#include <cstdint>
#include <memory>

#include "core/status.h"
#include "render/frontend/course_card_trail.h"
#include "rhi/gpu.h"

namespace kamata::render {

class CourseCardTrailPass {
 public:
  // `framesInFlight` triangle buffers are kept, so a tick may be recorded while the GPU still reads an earlier one. Throws rhi::Error for no frame in flight or a device failure.
  CourseCardTrailPass(rhi::Device& device, std::uint32_t framesInFlight);
  ~CourseCardTrailPass();
  CourseCardTrailPass(const CourseCardTrailPass&) = delete;
  CourseCardTrailPass& operator=(const CourseCardTrailPass&) = delete;

  // One tick of the trail at the HUD layer's scale `layerScale` (`hudLayerScale` of the target): both buffers tinted, then their triangles drawn. `slot` picks the triangle buffer (modulo
  // `framesInFlight`). **The triangles are written into the mapped buffer when this is called, with no fence:** the caller must have waited for the GPU to finish the last submission that recorded with the same
  // slot. The pictures are `trail.width` (the layer's width on the game's scale) by 448 times the scale, made again (black) when either changes, and cleared to black after `reset`. Fails, touching nothing, for a record over the capacity or a zero scale.
  core::Status advance(rhi::CommandList& cl, const CourseCardTrail& trail, std::uint32_t layerScale, std::uint32_t slot);

  // The latest A and B in the shader-read state, and their descriptor heap indices (A then B: `kBoundPicture0`, `kBoundPicture1`) for `HudPass::record`. Makes the pictures (black) when the scale or `layerWidth` has
  // changed or none was made, so a frame drawn before the first tick shows black.
  std::array<std::uint32_t, 2> bind(rhi::CommandList& cl, std::uint32_t layerScale, float layerWidth);

  // The card starts again (`0x27DF70`): the next `advance` or `bind` clears both buffers to black first.
  void reset();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::render
