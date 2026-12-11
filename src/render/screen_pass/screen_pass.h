#pragma once
// The pass that draws a screen outside the race (docs/behaviour/render-screen.md; register D520): a `ScreenDraw` into a picture of the game's 640 x 448 screen times a whole number, cleared to black
// first, and the picture shown on the output 4:3 and centred (`PictureResolve`). One pass draws any screen's list; a screen is its images (given when the pass is made) and its builder. The picture has
// no history: every call draws a whole picture. The picture is made again when the output needs another whole multiple of the screen (a change of the output's height).
// It records into a command list the caller owns, as the post passes do, and draws into any RGBA8 target (the swap chain's buffer, an offscreen texture for a shot).
#include <cstdint>
#include <memory>
#include <span>

#include "core/status.h"
#include "render/frontend/screen_draw.h"
#include "render/frontend/screen_fill.h"
#include "render/picture_view.h"
#include "render/targets/picture_upload.h"
#include "rhi/gpu.h"

namespace kamata::render {

class ScreenPass {
 public:
  // Uploads `images` as RGBA8 (`ScreenQuad::image` indexes them) and makes the pipelines. `framesInFlight` primitive buffers are kept, so a picture may be recorded while the GPU still reads an earlier
  // one. Throws rhi::Error for no frame in flight, an image that is not RGBA8 of its size, or a device failure.
  ScreenPass(rhi::Device& device, std::span<const PictureView> images, std::uint32_t framesInFlight);
  // The same over pictures prepared on another thread (`preparePictures`): only their copy list is made here (submit thread), not waited for: the pass's first picture follows it on the queue.
  ScreenPass(rhi::Device& device, PreparedPictures&& images, std::uint32_t framesInFlight);
  ~ScreenPass();
  ScreenPass(const ScreenPass&) = delete;
  ScreenPass& operator=(const ScreenPass&) = delete;

  // Draws `draw` into the pass's picture and shows the picture on `output` (RGBA8, any size; the pass puts it in the render-target state). `slot` picks the primitive buffer (modulo `framesInFlight`).
  // **The primitives are written into the mapped buffer when this is called, with no fence:** the caller must have waited for the GPU to finish the last submission that recorded with the same slot.
  // Fails, touching nothing, for a draw the encoding refuses (`buildScreenQuads`) or an output that is not RGBA8. `fill` enlarges the shown picture (`PictureResolve`, screen_fill.h); none shows it 4:3.
  core::Status record(rhi::CommandList& cl, const ScreenDraw& draw, rhi::Texture& output, std::uint32_t slot, const ScreenFill& fill = {});

  // The picture and its copy go (retired: a frame in flight may still read them) until the next `record` makes them again (memory audit 2026-12-10, C: a race holds none of the screens' pictures). A screen
  // is drawn whole every picture, so nothing is lost.
  void releasePicture();

 private:
  ScreenPass(rhi::Device& device, PreparedPictures&& images, std::uint32_t framesInFlight, bool wait);
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::render
