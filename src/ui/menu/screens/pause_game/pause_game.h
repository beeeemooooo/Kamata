#pragma once
// Screen P0, the pause menu and its sound page (docs/behaviour/menus/pause_game.md): the game's `0x25CCC0`, run by the race's tick (`0x212748`) while the race is paused. A race-side screen: the race's own screen in
// `host` steps it over the race, one call a tick, with the pads' words; the result is typed (below). Ported from the decompile; walk W8.
#include <array>
#include <cstddef>
#include <cstdint>

#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepPauseGame(MenuKit& kit, std::size_t row);

namespace pause_game {

// What the function returns, in `MenuResult::code` (the function's own return value). `Exit` means the pause ends: 0 resumes the race, 2 retires from it, 4 leaves it for the menus, 5 is the results'. Any other
// value is the pause going on (the state's number plus six: `Stay`).
inline constexpr std::uint32_t kResume = 0, kRetire = 2, kQuit = 4, kResultsDone = 5;

// The pause's state word (0x333E08): 0 opening, 1 the item list, 2 the retire confirmation's fade, 3 the RETRY / QUIT page, 4 the leave, 10 the sound page, 0x14 the closing fade.
inline constexpr std::uint32_t kStateOpening = 0, kStateList = 1, kStateRetireFade = 2, kStateRetirePage = 3, kStateLeave = 4, kStateSound = 10, kStateClosing = 0x14;

// The words the game keeps outside the menu block, in `MenuState::outside` (inputs the host lends each tick, the test module takes them from the trace's blocks at the tick's end): the race mode
// (`0x1DBFCE0`: 0 Grand Prix, 1 to 6 the others), the pad port that drives the pause (`0x1DC015C`) and the two halfwords after `0x1DC0B80` (a per-port flag: "touched").
// `kOutsideLetters` is the word `0x1E30B08`: the loader's handle of the 3D letters' model, the first argument of the letter helper `0x258CD8` (a loader address: the host lends whatever it uses).
inline constexpr std::size_t kOutsideMode = outside_word::kRaceMode, kOutsidePort = outside_word::kRacePort, kOutsideTouch = outside_word::kRaceTouch, kOutsideLetters = outside_word::kRaceLetters;   // the results use the kit's names

// The pause's own words, in order: its pool in `MenuState::screen` holds these as the game's words (the test module seeds them from the trace at the start of a pause and compares them every tick). The game keeps
// them in its small-data area (gp = 0x33A670) and, for the music choice, in the race's block.
inline constexpr std::array<std::uint32_t, 16> kPoolAddresses = {0x333E00, 0x333E04, 0x333E08, 0x333E0C, 0x333E40, 0x334BC0, 0x334BC4, 0x334BC8, 0x1DC0040, 0x333DBC,
                                                                 0x1DABF38, 0x1DABF3C, 0x1DABF40, 0x1DABF44, 0x1DABF48, 0x1DABF4C};
enum PoolWord : std::size_t {
  kCursor,      // 0x333E00: the selected item
  kCounter,     // 0x333E04: the state's tick counter
  kState,       // 0x333E08
  kTimer,       // 0x333E0C: the second counter (a fade, a pulse)
  kEditing,     // 0x333E40: the sound page is in edit mode
  kPointerX,    // 0x334BC0: the cursor's place (the ring's centre)
  kPointerY,    // 0x334BC4
  kSavedBytes,  // 0x334BC8: the three volumes and the sound output mode as the page found them (restored by cancel)
  kMusicChoice, // 0x1DC0040: the track chosen on the sound page (-1 none)
  kScroll,      // 0x333DBC: the sound page's scrolling track title
  kAnimation,   // 0x1DABF38 to 0x1DABF4C: entry 5 of the animation table (the lap list's), six words (`kit::ext::race::Animation`)
};

}  // namespace pause_game

}  // namespace kamata::ui::menu
