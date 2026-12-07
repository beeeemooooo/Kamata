#pragma once
// The music player (docs/behaviour/menus/music_player_room.md, docs/status/k8/music-player.md): what the demo handler in its preview mode (`0x20005`) calls once a tick over the preview race, `0x2A5C70`. A race-side
// screen: the host's music player screen steps it after each tick of the preview demo (outside the dispatcher, as the replay's overlay) and draws its picture over the race's frame. Each tick: the panel's fade, the
// overlay while it is shown (`0x2A59E8`), then the machine (music_room_machine.h) over the pad's edge, the track table read from the executable and the menus' sound services. The result's `code` is the machine's
// answer (`music_room::kAnswer*`, the game's return value: -99 starts the demo's fade out).
//
// The player's words are the game's globals: they live in the screen's pool, made from the executable's data at the first tick that finds them unmade and kept from one visit to the next (the cue counter, the list
// indexes, the voice handles). The preview's load resets what `0x2A4858` resets (`music_room::prepareVisit`). With no executable reader lent the step is unported (`unportedScreen`), not a player with no tracks.
#include <cstddef>
#include <cstdint>

#include "ui/menu/machine/menu_screen.h"
#include "ui/menu/screens/music_room/music_room_machine.h"

namespace kamata::ui::menu {

MenuResult stepMusicRoomScreen(MenuKit& kit, std::size_t row);

namespace music_room {

// The screen's pool: whether the words were made, then the words.
struct MusicRoomPool {
  std::uint32_t made = 0;
  MusicRoom room;
};

// What the preview's load (`0x2A4858`) does to the player's words before the first tick of a visit (the words are made first when no visit made them).
void prepareVisit(MenuState& state, std::size_t row, const kit::ext::exe::ExeReader& image);
// The machine's answer a step returned.
inline std::int32_t answerOf(const MenuResult& result) { return static_cast<std::int32_t>(result.code); }

}  // namespace music_room

}  // namespace kamata::ui::menu
