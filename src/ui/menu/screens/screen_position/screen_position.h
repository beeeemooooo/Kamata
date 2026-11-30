#pragma once
// Screen 09, the screen position page of the options (docs/behaviour/menus/screen_position.md): `0x2C1570`, a machine over the table `0x316B58` (fade in, the adjustment, fade out). The arrows move the picture's
// place by 2 (x and y, -16 to 16), Start puts it back to the centre, the decision keeps it (into the record), the cancel button puts back what the page found. Ported from the decompile, walk W3.
#include <array>
#include <cstddef>
#include <cstdint>

#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepScreenPosition(MenuKit& kit, std::size_t row);

namespace screen_position {

// The screen's own words, in order: its pool holds these as the game's words (the test module seeds them from the trace at a row's entry and compares them every tick). The step word and the two settings are in
// the small-data area (gp = 0x33A670); the machine's record is the word at 0x3349C4's (RAM 0x1DAC340); the four arrow animations are entries 4 to 7 of the table 0x1DABEC0 (six words each).
inline constexpr std::array<std::uint32_t, 31> kPoolAddresses = {
    0x3349C0, 0x1DAC340, 0x1DAC344, 0x1DAC348, 0x1DAC34C, 0x334E0C, 0x334DC0,
    0x1DABF20, 0x1DABF24, 0x1DABF28, 0x1DABF2C, 0x1DABF30, 0x1DABF34,    // entry 4: the up arrow
    0x1DABF38, 0x1DABF3C, 0x1DABF40, 0x1DABF44, 0x1DABF48, 0x1DABF4C,    // entry 5: the down arrow
    0x1DABF50, 0x1DABF54, 0x1DABF58, 0x1DABF5C, 0x1DABF60, 0x1DABF64,    // entry 6: the left arrow
    0x1DABF68, 0x1DABF6C, 0x1DABF70, 0x1DABF74, 0x1DABF78, 0x1DABF7C};   // entry 7: the right arrow
enum PoolWord : std::size_t {
  kStep,         // 0x3349C0: 0 not set up, 1 running, 2 finished
  kMachineState, // 0x1DAC340: the machine's state (0: its table has one entry)
  kHandler,      // 0x1DAC344: the handler index (0 fade in, 1 the adjustment, 2 fade out)
  kFoundX,       // 0x1DAC348: x as the page found it (the cancel button puts it back)
  kFoundY,       // 0x1DAC34C: y as the page found it
  kOffsetX,      // 0x334E0C: the picture's horizontal place, -16 to 16 (the game's CRT display x is `x * 4 + 0x28C`)
  kOffsetY,      // 0x334DC0: the vertical place, -16 to 16 (display y `y + 0x32`)
  kArrows,       // entries 4 to 7 of the animation table, six words each (kit/ext/race_helpers.h `Animation`)
};
inline constexpr int kFirstArrowEntry = 4, kArrowCount = 4;
// The host does not read the two settings: a PC window has no CRT display registers to move (register D1772). They reach the record on the decision (`option_word_a`, `option_word_b`).

}  // namespace screen_position

}  // namespace kamata::ui::menu
