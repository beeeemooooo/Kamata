#pragma once
// Screen 0B, the music player's time of day (docs/behaviour/menus/music_player.md): `0x292798`, reached from the options' MUSIC PLAYER item. State 0 asks for a time of day (DAY, EVENING, NIGHT: three names in 3D
// letters between two arrows); the cancel button goes back to the options, the decision writes the race hub's time of day and goes on to the hand-off. In the first version NOTHING REACHES THIS SCREEN (owner decision
// 2026-11-27, debt D2014): the options' MUSIC PLAYER item shows Kamata's coming-soon notice at once (options_menu.cpp), so the time of day is never asked. State 0 stays as the post-launch port's start, ported from the
// decompile and walked (W3's rows `music_player` and `music_player_cancel`, which run the screen on its own); the hand-off (the game's states 1 to 3: the sound reset, the race loader, the demo handler's preview mode,
// docs/behaviour/menus/music_player_room.md) is not ported (the code of 2026-11-26 is in the history before this change).
#include <array>
#include <cstddef>
#include <cstdint>

#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepMusicPlayer(MenuKit& kit, std::size_t row);

namespace music_player {

// The screen's own words, in order (as `options_menu::kPoolAddresses`): the race hub's time of day, which the decision writes.
inline constexpr std::array<std::uint32_t, 1> kPoolAddresses = {0x1DBFCFC};
enum PoolWord : std::size_t {
  kTimeOfDay,   // 0x1DBFCFC: 0 day, 1 evening, 2 night
};

}  // namespace music_player

}  // namespace kamata::ui::menu
