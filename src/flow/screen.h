#pragma once
// A screen of the game outside the race (the logo, the title; later the menus): the unit the mode machine steps. A screen is state and a step, nothing else: it reads what the
// player did in the tick, may draw from the C library's random stream, and says whether it is done. It draws nothing itself: what a screen shows is the business of the layer
// that implements it (ui), read by the renderer through plain data.
#include <cstdint>

#include "core/library_random.h"
#include "core/shake_pair.h"
#include "flow/pad_words.h"

namespace kamata::flow {

// What the player did in the tick: the pad's Start button and its two upper shoulder buttons, as levels (held, not edges). Named by button; what a screen makes of L1 and R1 is its own
// (the opening cinematic's view keys: host/cinematic_flow_screen.cpp, docs/behaviour/cinematic.md 2.4). The three levels are what every screen before the menus reads and they are unchanged.
// `pads` are the words of both pads as the game's pad driver leaves them (pad_words.h), for the menus; nothing before them reads it, and a host that has no menus leaves it zero.
struct ScreenInput {
  bool start = false;
  bool l1 = false;   // the pad word's 0x4
  bool r1 = false;   // the pad word's 0x8
  PadWordsPair pads{};
};

// How a screen ended, read after a step that returned Done, for a screen with more than one way out (the title's three: docs/behaviour/title-screen.md 2). The flow decides what follows; the screen
// does not know the modes.
enum class ScreenExit : std::uint8_t {
  Next,      // the one way out of a screen that has one
  Menus,     // the player pressed Start
  Demo,      // the time-out with the demo's turn
  Attract,   // the time-out with the attract script's turn (the cinematic), and the end of the wait before it
  Finished,  // the race ran to its end, a finish or the time limit: the game's results follow (race-flow-host.md 2)
  Restart,   // the pause menu's retire: the same race again, as a fresh load
  Left,      // the pause's quit: the menus
  Replay,    // the results' REPLAY choice, and the Replay's own end: the screen it leads to is the Replay, and the Replay leads back to the results (K6 H1c, D1126)
  Back,      // the player pressed Start in a wait that was loading something for the next mode and cancelled it: the screen before it, as a new one (the loading screen: docs/behaviour/loading-screen.md 4.1);
             // and, from the menus, the way back to the title
  RaceChosen,     // the menus' typed race choice (K8): the wait for its load and the race follow; the host reads which race from the menus' screen
  Ending,         // the menus' way out to the ending: the Grand Prix runner has written the attract list's handler 0x60003 (the career is complete); the ending's end leads back to the menus
  RoundFinished,  // a race that was a round of the Grand Prix ran to its end: the menus' runner shows the standings, so the menus follow and not the results
  MusicPlayer,    // the menus' way out to the options' music player (its preview loaded behind the menus' poll); the player's end leads back to the menus, which are told so
};

// What the mode machine lends a screen for a tick: the one random stream of the program's run, which the next screen continues (the game's `rand` is one state across its
// modes, and the demo race's camera draws from it).
struct ScreenContext {
  core::LibraryRandomStream& random;
  // How the screen before this one ended, for a screen that is entered from more than one (the loading screen: the title's Demo turn waits for a race, its Attract turn for the cinematic, docs/behaviour/flow.md 5.2).
  // `Next` for a mode the flow starts in or enters from one screen only; the flow sets it, a screen never writes it.
  ScreenExit entered = ScreenExit::Next;
  // The flow's ticks before this one (0 on the program's first tick): the game's own tick number less the boot's ticks the program does not run (docs/behaviour/demo-selector.md 5).
  std::uint64_t tick = 0;
  // The camera path's shake pair (core/shake_pair.h): the game has one for the whole run, as it has one `rand` state, so the race and the demo take it from here at their first tick and leave it here. Null in a
  // context made by hand for a screen that never reaches a shaking shot.
  core::ShakePair* shake = nullptr;
};

enum class ScreenStatus : std::uint8_t {
  Running,   // the next tick is this screen's too
  Done,      // this was the screen's last tick: the next tick belongs to the next mode
};

class Screen {
 public:
  virtual ~Screen() = default;
  virtual ScreenStatus step(const ScreenInput& input, ScreenContext& context) = 0;
  virtual ScreenExit exit() const { return ScreenExit::Next; }
};

}  // namespace kamata::flow
