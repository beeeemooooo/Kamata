#pragma once
// The draw side of the ending's late picture fill (K8, host/ending_picture_fill.h): before a menu frame is drawn, the slot sheets the frame's pictures are drawn from are written with the pictures `EndingPictureFill`
// decodes, through `render::MenuRecorder::replaceSheet`. A frame with no picture to change costs nothing. On the thread that draws; not thread safe.
#include "host/ending_picture_fill.h"
#include "render/frame/menu_recorder.h"
#include "view/menu_calls.h"

namespace kamata::host::live {

class EndingPictureWriter {
 public:
  // `recorder` and `fill` outlive this; the slots it tracks are this recorder's.
  EndingPictureWriter(render::MenuRecorder& recorder, const EndingPictureFill& fill) : recorder_(recorder), slots_(fill) {}

  // Throws rhi::Error for a device failure.
  void sync(const view::MenuCallFrame& frame) {
    for (const EndingSlots::Write& write : slots_.sync(frame)) recorder_.replaceSheet(static_cast<std::size_t>(write.sheet), write.picture);
  }

 private:
  render::MenuRecorder& recorder_;
  EndingSlots slots_;
};

}  // namespace kamata::host::live
