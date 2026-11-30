#pragma once
// The coming-soon notice: Kamata's own message over a menu, for the parts of the game the first version leaves out (owner decisions 2026-11-26, VS, debt D2009; 2026-11-27, the options' MUSIC PLAYER, debt D2014).
// THIS IS NOT THE GAME'S BEHAVIOUR: the game's items enter their screens (VS: screen 0x0D and the VS states; the music player: the demo handler's preview mode). The notice draws two lines in the game's font and
// colour (the message style of screen 0x1E, `mode_slot_empty`): the part's name, then "COMING SOON". Its text is the kit's runtime text, not an executable string. Each part's own notice ends with the part's
// post-launch update, which deletes its call of this file (and this file with the last one).
#include <cstdint>
#include <string_view>

#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu {

// A notice's state, kept in the pool of the screen that shows it: whether it is up and the ticks since it opened.
struct ComingSoonNotice {
  std::uint32_t open = 0;
  std::uint32_t ticks = 0;
};

// How long a notice stays when nobody closes it, in ticks.
inline constexpr std::uint32_t kComingSoonTimeout = 240;

inline void openComingSoon(ComingSoonNotice& notice) { notice = {1, 0}; }

// One tick of the notice, drawn over what the screen has drawn: `title` and "COMING SOON" in `colourId`'s colour, then the close test (decision or cancel button, or the timeout). Closing clears `open` and the
// idle timer; the screen then goes on as it chooses. The tick that opens the notice does not poll the buttons (the tick's own decision edge opened it).
void stepComingSoon(MenuKit& kit, ComingSoonNotice& notice, std::string_view title, int colourId);

}  // namespace kamata::ui::menu
