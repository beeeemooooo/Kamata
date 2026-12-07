#pragma once
// The modes of the game that Kamata runs as a program, in the order of the first run of a start (Cinematic and Results come after the demo, and Race is last, so that a list indexed by mode keeps the title's, the loading screen's and the demo's places) (docs/behaviour/flow.md 1 and 2; the plan: docs/status/frontend-flow.md). The original keeps the mode in a handler word
// (0x334E04: 0x50000 the menus, 0x60001 the attract, 0x20000 the race) that its main loop calls once a tick; Kamata keeps it as this enumeration, and a mode is added with the
// screen that fills it (the menus with the menus), never ahead of it.
//
// The game's boot (ticks 4 to 31 of the attract loop: the library's and the sound driver's set-up, the archive and model loaders) has no mode here: Kamata's loader
// replaces it, and it has run before the window shows the first picture.
#include <cstddef>
#include <cstdint>

namespace kamata::flow {

enum class Mode : std::uint8_t {
  Logo,    // the Namco logo (the original's mode A, ticks 32 to 359)
  Title,   // the title and PRESS START
  Loading, // the "Now Loading" screen: the game's wait while the demo race loads (docs/behaviour/loading-screen.md); only a run with the screen has this mode
  Demo,    // the demo race of the attract loop: a screen whose step runs the race (docs/behaviour/flow.md 5)
  Cinematic,  // the opening cinematic: the 6-tick set-up (the game's ticks 360 to 365) and the script (366 to 3515); only a run that has the screen has this mode (docs/behaviour/flow.md 5.7)
  Results,  // the results of the race that ended (the game's, K8 H4); only a run that has the screen has this mode
  Race,     // the player's race: a screen of the host that steps the race over the controllers (race-flow-host.md 2); a run with no such screen leaves the race to the host's loop
  Replay,   // the game's Replay of the race that was finished, chosen at the results and ending back at them (K6 H1c, D1126); only a run that has the screen has this mode
  Menus,    // the game's menus (K8): one screen of the flow that holds every menu screen inside it (the dispatcher's own machine, docs/behaviour/menus.md); only a run that has the screen has this mode
  Ending,   // the game's ending and the staff roll (the handlers 0x60003 and 0x60004 of the attract list), entered from the menus and ending back at them (K8); only a run that has the screen has this mode
  MusicPlayer,  // the options' music player (the demo handler's preview mode, 0x20005): entered from the menus and ending back at them; only a run that has the screen has this mode
};

inline constexpr std::size_t kModeCount = static_cast<std::size_t>(Mode::MusicPlayer) + 1;   // the enumeration's size: an array indexed by mode (the host's pictures) has this many

}  // namespace kamata::flow
