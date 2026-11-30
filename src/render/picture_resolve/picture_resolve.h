#pragma once
// Shows a picture of the game's screen on an output (docs/behaviour/render-screen.md 2; register D520): the picture is the 640 x 448 screen times a whole number (`pictureScale`), the output any size; the
// picture is resampled once with the HUD's box filter, shown 4:3 at the output's height and centred, black at the sides. The passes that draw a screen of their own (`LogoPass`, `ScreenPass`) end with
// it, so the rule of how such a picture reaches the output is written once.
#include <cstdint>
#include <memory>

#include "render/frontend/screen_fill.h"
#include "rhi/gpu.h"

namespace kamata::render {

// The whole number of picture pixels a pixel of the game's screen is drawn as for an output `outputWidth` x `outputHeight` (`hudLayerScaleFor`: the height the picture is shown at, which is the output's unless it is narrower than 4:3), and the
// description of the picture's texture at it (RGBA8, a render target that is read).
std::uint32_t pictureScale(std::uint32_t outputWidth, std::uint32_t outputHeight);
rhi::TextureDesc pictureDesc(std::uint32_t scale, const char* name);

class PictureResolve {
 public:
  // Makes the pipeline. Throws rhi::Error for a device failure.
  explicit PictureResolve(rhi::Device& device);

  // Appends the resample of `picture`, which the caller's descriptor set holds at `heapIndex` of the descriptor heap, to `cl`: every pixel of `output` (RGBA8) is written. Puts the picture in the
  // shader-read state and the output in the render-target state. `fill` enlarges the picture about its centre line (screen_fill.h: the cinematic's cards in the window); none shows it 4:3 as it is.
  void record(rhi::CommandList& cl, rhi::Texture& picture, std::uint32_t heapIndex, rhi::Texture& output, const ScreenFill& fill = {}) const;

 private:
  std::shared_ptr<rhi::Pipeline> pipeline_;
};

}  // namespace kamata::render
