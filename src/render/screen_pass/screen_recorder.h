#pragma once
// A screen's pictures, recorded and submitted (docs/behaviour/render-screen.md 3.4; register D520): one owner of a `ScreenPass` and of the slots of its primitive buffers. A picture is a `ScreenDraw`, drawn
// whole every time (a screen outside the race has no history), into any RGBA8 render target (a swap chain's buffer, an offscreen texture), which is given `finalUse` as its last use, as the frame
// recorder's is. Not thread safe: the submit thread's.
#include <cstdint>
#include <span>

#include "core/outcome.h"
#include "render/frontend/screen_draw.h"
#include "render/screen_pass/screen_pass.h"
#include "render/picture_view.h"
#include "render/targets/picture_submit.h"
#include "rhi/gpu.h"

namespace kamata::render {

class ScreenRecorder {
 public:
  // Uploads `images` and makes the pass; `frameSlots` pictures may be in flight. Throws rhi::Error for a device failure. `device` must outlive the recorder.
  ScreenRecorder(rhi::Device& device, std::span<const PictureView> images, unsigned frameSlots = 2);
  // The same over pictures prepared on another thread (`preparePictures`): their copy list is made here, not waited for (`ScreenPass`).
  ScreenRecorder(rhi::Device& device, PreparedPictures&& images, unsigned frameSlots = 2);

  // Draws `draw` into `output` and gives `output` `finalUse`. Returns the fence value the GPU reaches after it. Fails, with nothing drawn, for a draw the pass refuses; the list begun is submitted as
  // far as it was recorded.
  core::Outcome<std::uint64_t> draw(const ScreenDraw& draw, rhi::Texture& output, std::uint32_t finalUse, const ScreenFill& fill = {});   // `fill`: ScreenPass::record's

  // The pass's picture goes until the next draw (`ScreenPass::releasePicture`).
  void releasePicture() { pass_.releasePicture(); }

 private:
  ScreenPass pass_;
  PictureSlots slots_;   // the pass's primitive buffers, by picture in flight
};

}  // namespace kamata::render
