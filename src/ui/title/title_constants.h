#pragma once
// The words of the executable's data section the title reads (docs/behaviour/title-screen.md 3): the sprite table of `0x2494C8` and the counter values at which its four sprites come in. The caller reads
// them once at load from the user's executable (`assets::readTitleWords`, a release row) and hands them in; the screen keeps no copy of the game's data in the program. The immediates of the game's code (the
// fade's length, the grid's formulas) are constants of the screen's code.
#include <array>
#include <cstdint>

#include "view/title_frame.h"

namespace kamata::ui {

struct TitleConstants {
  std::array<std::uint64_t, 3 * view::kTitleSprites> spriteTable{};   // 0x32A700: per sprite the texture word, then the first corner's (uv, xy) word and the second's
  std::array<std::int16_t, view::kTitleSprites> spriteDelay{};         // 0x333C50: the counter (less 30) after which the sprite is drawn: 180, 210, 240, 300
};

}  // namespace kamata::ui
