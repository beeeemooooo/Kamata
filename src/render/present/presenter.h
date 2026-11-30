#pragma once
// The presenter (PLAN 6.3, docs/behaviour/render-present.md 3): what the frame loop talks to for timing and for the picture's destination. One interface, so that
// the own pacer, a vendor's frame-generation swap chain (K9) and the deterministic mode can stand behind the same loop. The loop is:
//
//   timing = presenter.beginFrame();        // waits for the picture's time, says whether to step a tick and how far between ticks to draw
//   step the simulation timing.ticks times;   // one tick, never more, unless the pacing catches up (pacer.h `Pacing::catchUp`)
//   record the frame into presenter.target();
//   presenter.endFrame();                   // hands the picture over
//
// The picture is drawn into `target()`, an RGBA8 render target of the output's size: the composition pass writes it (render/post). Which texture it is
// changes per frame for a swap chain (its buffers rotate), so a caller asks again each frame.
#include "render/present/frame_pacer.h"
#include "rhi/gpu.h"

namespace kamata::render {

// The timing is the `FramePacer`'s (`beginFrame`, `endFrame`); the presenter adds where the picture is drawn.
class Presenter : public FramePacer {
 public:
  // Where this frame's picture is drawn; valid until `endFrame`.
  virtual rhi::Texture& target() = 0;
};

}  // namespace kamata::render
