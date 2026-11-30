#include "ui/loading/loading_screen.h"

#include "ui/loading/loading_look.h"

namespace kamata::ui {

view::LoadingFrame LoadingScreen::step(bool start) {
  view::LoadingFrame frame;
  frame.tick = tick_;
  const std::uint32_t counter = tick_ + 1;
  if (counter <= timeline_.loadTicks) {
    fillLoadingPicture(frame, constants_, counter);
    // Start cancels the load at this call when the load's step word is below 0x1A after the call's load step: the counters up to `cancelUntil`, and never the load's last call, whose word is 0x1D (4.2).
    // The tick still draws its picture (4.1).
    if (start && counter < timeline_.loadTicks && counter <= timeline_.cancelUntil) frame.exit = view::LoadingExit::Back;
    if (timeline_.forCinematic && counter == timeline_.loadTicks) frame.exit = view::LoadingExit::Cinematic;
  } else {
    frame.exit = view::LoadingExit::Demo;   // the race handler's first call: a black picture, and Start is not read for the load (4.4)
  }
  if (frame.done()) {
    tick_ = 0;
  } else {
    ++tick_;
  }
  return frame;
}

}  // namespace kamata::ui
