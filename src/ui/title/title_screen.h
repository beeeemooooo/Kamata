#pragma once
// The title screen (docs/behaviour/title-screen.md; D497): the game's title state machine (`TitleMachine`) with Kamata's own answers to the calls it makes (`TitleStandIns`), and the picture's arguments
// (`fillTitlePicture`) as `view::TitleFrame`. `TitleScreen::step` is one tick of the game's handler `0x24EBB8`: it takes the pad's Start and returns the tick's picture. Nothing here reads a file, draws, or
// draws a random number (the title's path calls no `rand`: docs 6). When the frame is done, the machine has started over (it shows state 0, not the state 2 or 3 it left for) and the next call begins a new
// title; the toggle word, which the game keeps in its globals, is kept.
#include <cstdint>

#include "ui/title/title_constants.h"
#include "ui/title/title_machine.h"
#include "ui/title/title_stand_ins.h"
#include "view/title_frame.h"

namespace kamata::ui {

class TitleScreen {
 public:
  explicit TitleScreen(const TitleConstants& constants, std::uint32_t bankLoadCalls = kTitleBankLoadCalls) : constants_(constants), standIns_(bankLoadCalls) {}

  view::TitleFrame step(bool start);

  const TitleMachine& machine() const { return machine_; }

 private:
  TitleConstants constants_;
  TitleStandIns standIns_;
  TitleMachine machine_;
  std::uint32_t tick_ = 0;
};

}  // namespace kamata::ui
