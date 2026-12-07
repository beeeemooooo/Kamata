#pragma once
// Screen 0B, the music player's time of day (docs/behaviour/menus/music_player.md): `0x292798`, reached from the options' MUSIC PLAYER item. State 0 asks for a time of day (DAY, EVENING, NIGHT: three names in 3D
// letters between two arrows); the cancel button goes back to the options, the decision writes the race hub's time of day and goes on to the hand-off (states 1 to 3, ported from the disassembly, walked on W3c):
// the hub's mode and class are written and the sound reset, then the race loader is polled under the loading animation, then the screen returns an `Exit` with `kMenuExitMusicPlayer`. The music player itself (the demo handler's preview mode, docs/behaviour/menus/music_player_room.md)
// is a game state outside the menus, which the host runs; when it is left the menus go on in the options' state -1, as the game's do. State 0 ported from the decompile, walk W3.
#include <array>
#include <cstddef>
#include <cstdint>

#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepMusicPlayer(MenuKit& kit, std::size_t row);

namespace music_player {

// The screen's own words, in order (as `options_menu::kPoolAddresses`): the race hub's time of day, which the decision writes, and the hub's mode and class words, which the hand-off writes for the race loader
// (`0x217678` reads them: mode 8 with class 1 is the music player's preview; the host's loader reads them back, `host::MenuFlowScreen`).
inline constexpr std::array<std::uint32_t, 3> kPoolAddresses = {0x1DBFCFC, 0x1DBFCE0, 0x1DBFCEC};
enum PoolWord : std::size_t {
  kTimeOfDay,   // 0x1DBFCFC: 0 day, 1 evening, 2 night
  kHubMode,     // 0x1DBFCE0: the race mode, 8 (`core::RaceMode::Demo`) from the hand-off on
  kHubClass,    // 0x1DBFCEC: the class word, 1 from the hand-off on (with mode 8: the preview, not the attract's demo)
};
inline constexpr std::uint32_t kPreviewClass = 1;

}  // namespace music_player

}  // namespace kamata::ui::menu
