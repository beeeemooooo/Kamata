#pragma once
// The pass that draws the Namco logo (docs/behaviour/render-logo.md; K3b logo L3): the logo's own picture, a double buffer of the game's 640 x 448 screen times a whole number, drawn field by field
// from a `LogoDraw` and shown on the output 4:3 and centred on black. The picture is **not** the scene and not the 2D layer: the feedback of the first phase adds the picture of the field before
// it (a persistent target pair, the one thing the other passes have no model for but the temporal resolve's history), so the pair lives from one field to the next and the caller says when the logo
// starts again (`restart`). The pair is made again, and the history dropped, when the output needs another whole multiple of the screen (a change of the output's height).
// It records into a command list the caller owns, as the post passes do, and draws into any RGBA8 target (the swap chain's buffer, an offscreen texture for a shot).
#include <cstdint>
#include <memory>
#include <span>

#include "core/status.h"
#include "render/frontend/logo_draw.h"
#include "render/frontend/logo_model.h"
#include "render/targets/picture_upload.h"
#include "rhi/gpu.h"

namespace kamata::render {

class LogoPass {
 public:
  // Uploads the logo file's images as RGBA8 (image `i` of `LogoSprite::image` is `images[i]`: `assets::toRgba8` makes the bytes) and the model's triangles, and makes the pipelines. `framesInFlight` primitive
  // buffers are kept, so a field may be recorded while the GPU still reads an earlier one. Throws rhi::Error for no frame in flight, an image that is not RGBA8 of its size, a model whose sphere picture is
  // not one of the images or whose parts do not lie in its vertices, or a device failure.
  LogoPass(rhi::Device& device, std::span<const PictureView> images, const LogoModel& model, std::uint32_t framesInFlight);
  ~LogoPass();
  LogoPass(const LogoPass&) = delete;
  LogoPass& operator=(const LogoPass&) = delete;

  // Draws `draw` into the logo's picture and shows the picture on `output` (RGBA8, any size; the pass puts it in the render-target state). `slot` picks the primitive buffer (modulo `framesInFlight`).
  // **The primitives are written into the mapped buffer when this is called, with no fence:** the caller must have waited for the GPU to finish the last submission that recorded with the same slot.
  // Fails, touching nothing, for a draw over the capacity, a sprite that names an image the pass does not hold, or an output that is not RGBA8. A recorded field is the next field's history whether or not the
  // caller submits the list: submit what is recorded.
  core::Status record(rhi::CommandList& cl, const LogoDraw& draw, rhi::Texture& output, std::uint32_t slot);

  // The picture of the last field again on `output`, for a picture between two ticks: no field is drawn and the history stays. The picture pair is not remade for a new output size
  // (the next field does): the resample takes the picture's own. Fails, touching nothing, when no field has been drawn and for an output that is not RGBA8.
  core::Status show(rhi::CommandList& cl, rhi::Texture& output);

  // The logo begins again: the next field's feedback reads black.
  void restart();

  // The pictures and their depth go (retired: a frame in flight may still read them) until the next field makes them again; the logo begins again, as `restart` (memory audit 2026-12-10, C: a race holds none
  // of the screens' pictures). `holdsField` is false until a field is drawn after it.
  void releasePictures();
  bool holdsField() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::render
