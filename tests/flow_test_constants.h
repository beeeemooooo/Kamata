#pragma once
// The title's constants the flow tests share (sprite delays as the game's table gives them; the rest is not read by a flow test).
#include "ui/title/title_screen.h"

namespace kamata::tests {

inline ui::TitleConstants flowTestTitleConstants() {
  ui::TitleConstants c;
  c.spriteDelay = {180, 210, 240, 300};
  return c;
}

}  // namespace kamata::tests
