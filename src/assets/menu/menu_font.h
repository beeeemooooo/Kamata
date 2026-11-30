#pragma once
// The menus' fonts (docs/formats/MENU_ART.md 2). They are the text routine's (`0x250458`), the same tables the HUD reads (`HudRelease::font*`, `readHudFont`): this file only adds how a menu call names a font.
// A font number up to 100 is a descriptor and its position is in screen pixels; 101 and above (the routine tests `< 0x65`) is the descriptor `number - 100` with the position already in the chip's fixed point (x in sixteenths, y in
// eighths of a line, the screen offset not yet added) and the texture's last row one sixteenth shorter [observed @ 0x250458]. The menu set calls it once (105).
#include <cstdint>

#include "core/outcome.h"

#include "assets/hud/hud_font.h"

namespace kamata::assets {

// How many descriptors the table holds (0 to 22): the fonts the text routine can name below 100.
inline constexpr std::int32_t kMenuFontDescriptors = 23;
inline constexpr std::int32_t kFirstFixedPointFont = 101, kFixedPointOffset = 100;   // a font number from the first names its descriptor less the offset, in fixed point

struct MenuFontName {
  std::int32_t descriptor = 0;   // the row of the executable's font tables
  bool fixedPoint = false;       // the position is given in the chip's fixed point (the number was 101 or more)
};

// The descriptor and anchor a font number of a menu call names. Fails for a number the routine has no descriptor for (a number of 23 to 99 or from 123).
core::Outcome<MenuFontName> menuFontName(std::int32_t number);

}  // namespace kamata::assets
