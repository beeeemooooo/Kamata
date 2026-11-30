#pragma once
// The title screen's constants from the words the loader read of the executable (docs/behaviour/title-screen.md 3): the one place that knows both the assets layer's words and the ui layer's
// constants, so neither includes the other.
#include "assets/title_words.h"
#include "ui/title/title_constants.h"

namespace kamata::host {

inline ui::TitleConstants titleConstantsOf(const assets::TitleWords& words) {
  ui::TitleConstants constants;
  constants.spriteTable = words.spriteTable;
  constants.spriteDelay = words.spriteDelay;
  return constants;
}

}  // namespace kamata::host
