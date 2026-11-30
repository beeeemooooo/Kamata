#include "ui/title/title_screen.h"

#include "ui/title/title_look.h"

namespace kamata::ui {

view::TitleFrame TitleScreen::step(bool start) {
  standIns_.beginTick();
  const TitleStepResult result = machine_.step(start, standIns_);
  view::TitleFrame frame;
  frame.tick = tick_++;
  frame.exit = result.exit;
  frame.sounds = result.sounds;
  frame.fading = standIns_.fadeRan();
  frame.fadeAlpha = frame.fading ? standIns_.fadeAlpha() : 0;
  if (result.pictureDrawn) {
    frame.phase = view::TitlePhase::Running;
    frame.drawn = true;
    frame.counter = machine_.counter();
    fillTitlePicture(frame, constants_, machine_.counter());
  }
  if (frame.done()) {
    machine_.restart();
    standIns_.restartBank();
  }
  return frame;
}

}  // namespace kamata::ui
