#pragma once
// The "Now Loading" screen (docs/behaviour/loading-screen.md; D802): the game's wait while the demo race loads (`0x24EBB8` state 3), kept as the screen it was: the animation's counter, Start's cancelling of the
// load while it is early enough, and the black tick of the race's set-up. `LoadingScreen::step` is one tick of the handler's state 3: it takes the pad's Start and returns the tick's picture. Nothing here loads
// anything, reads a file, draws, or draws a random number (docs 6). When a frame says done, the screen has started over and the next call begins a new wait.
#include <cstdint>

#include "ui/loading/loading_constants.h"
#include "view/loading_frame.h"

namespace kamata::ui {

class LoadingScreen {
 public:
  // `timeline` is what the load of the next demo takes (docs 5.2): `loadTicks` animation ticks, then the set-up tick.
  LoadingScreen(const LoadingConstants& constants, const LoadingTimeline& timeline) : constants_(constants), timeline_(timeline) {}

  view::LoadingFrame step(bool start);

 private:
  LoadingConstants constants_;
  LoadingTimeline timeline_;
  std::uint32_t tick_ = 0;   // calls of `step` in this wait, 0 before the first
};

}  // namespace kamata::ui
