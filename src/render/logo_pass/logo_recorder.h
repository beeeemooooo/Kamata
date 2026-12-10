#pragma once
// The Namco logo's pictures, recorded and submitted (docs/behaviour/render-logo.md; D496): one owner of the logo's `LogoPass`, of the slots of its primitive buffers and of whether a field has been drawn.
// A field is the screen's tick (`view::LogoFrame` made into a draw list by the art the recorder was made from); a repeat is the last field again for a picture between two ticks, because the logo's glow
// reads the field before it, so a field is drawn once. The destination is any RGBA8 render target (a swap chain's buffer, an offscreen texture), given `finalUse` as its last use, as the frame recorder's
// is. Not thread safe: the submit thread's.
#include <cstdint>
#include <memory>

#include "core/outcome.h"
#include "render/logo_pass/logo_art.h"
#include "render/logo_pass/logo_pass.h"
#include "render/targets/picture_submit.h"
#include "rhi/gpu.h"
#include "view/logo_frame.h"

namespace kamata::render {

class LogoRecorder {
 public:
  // Uploads the art and makes the pass; `frameSlots` pictures may be in flight. Throws rhi::Error for a device failure. `device` and `art` must outlive the recorder.
  LogoRecorder(rhi::Device& device, const LogoArt& art, unsigned frameSlots = 2);

  // Draws the tick `frame` as the next field into `output` and gives `output` `finalUse`. Returns the fence value the GPU reaches after it. Fails, with the field not drawn, for a frame the art cannot make a
  // draw list of or a draw the pass refuses; the list begun is submitted as far as it was recorded.
  core::Outcome<std::uint64_t> drawField(const view::LogoFrame& frame, rhi::Texture& output, std::uint32_t finalUse);

  // The last field again (a picture between two ticks), on an output of any size; the field of `frame` is drawn instead when none has been drawn yet (the first picture of the logo has no tick before it).
  core::Outcome<std::uint64_t> repeatField(const view::LogoFrame& frame, rhi::Texture& output, std::uint32_t finalUse);

  // The pass's pictures go until the next field (`LogoPass::releasePictures`); a repeat before it draws the field.
  void releasePictures() { pass_.releasePictures(); }

 private:
  const LogoArt& art_;
  rhi::Device& device_;
  LogoPass pass_;
  PictureSlots slots_;   // the pass's primitive buffers, by field in flight; its count is the fields drawn
};

}  // namespace kamata::render
