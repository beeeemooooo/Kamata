#pragma once
// The mode machine (register D489): Logo, then Title, then the Loading wait and the Demo and back to the Title until the player starts the Race, one screen at a time. It steps the screen in front once a tick; a screen that says Done hands the next
// tick to the next mode. The race is a screen when the run has one (`Screens::race`); otherwise, when the machine reaches it, it stops and the host's race loop takes over (it knows the race's data and its inputs; this layer
// knows neither). Sections 2.1 to 2.6 and 5 of docs/behaviour/flow.md. The machine is deterministic: the same inputs in the same ticks give the same modes and the same random state.
#include <cstdint>
#include <memory>

#include "core/library_random.h"
#include "core/status.h"
#include "flow/held_mask.h"
#include "flow/mode.h"
#include "flow/screen.h"

namespace kamata::flow {

// The screens the machine runs, in order; they outlive it.
// `demo` may be null (a run that has no demo race: the tool that draws the logo, the tests of the screens before it): the title's turn for the demo then leads to the race, as it did before the
// demo was a mode. `loading` may be null (a run that does not show the wait): the title's turn for the demo then leads to the demo, as it did before the loading screen was a mode (D804).
struct Screens {
  Screen& logo;
  Screen* cinematic = nullptr;   // the opening cinematic (D870): after the logo and on the title's attract turn; null for a run that does not show it: the logo then leads to the title and the attract turn to the demo
  Screen& title;
  Screen* loading = nullptr;
  Screen* demo = nullptr;
  // The race, the results and the replay need the menus (`checkScreens`): the menus choose the race and every exit of the race leads back to them.
  Screen* race = nullptr;        // the player's race as a screen; null: the race is the host loop's and the machine stops when it reaches it (`--race`, the tools)
  Screen* results = nullptr;     // the game's results of a race that ran to its end (K8 H4, the host's `GameResults` over the menus' state), whose RETRY (`Restart`) is the wait; null: a finished race leads to the menus
  Screen* replay = nullptr;      // the game's Replay of the race that finished (K6 H1c): the results' REPLAY choice leads to it and its end back to the results; null: the results do not offer it
  // K8: the game's menus. A run that has them (`menus` set) sends the title's Start and the race's exits to them; a run that has none has no race screen and is the machine as it was. Edges: docs/behaviour/flow.md 6.
  Screen* menus = nullptr;       // every menu screen as one screen of the flow; its exit says what follows (`RaceChosen`: the load and the race, `Back`: the title, `Ending`: the ending)
  Screen* ending = nullptr;      // the ending and the staff roll the menus lead to when the career is complete; its end leads back to the menus; null: a menus exit `Ending` leads to the menus again (the ending is skipped)
  Screen* musicPlayer = nullptr; // the options' music player over its preview race (docs/behaviour/menus/music_player_room.md); its end leads back to the menus; null: a menus exit `MusicPlayer` leads to the menus again
};

// Whether the screens can be run by the machine: a race screen needs the loading screen, because the pause menu's retire is a fresh load that the wait holds (race-flow-host.md 2), a race, results or replay screen needs the menus, and an ending needs the
// menus it leads back to. Refuses, saying so, a set that has either without the other; the machine is made over a set that passed (it asserts it).
core::Status checkScreens(const Screens& screens);

// Whether a wait that was entered as `entered` is the wait for the player's race (the pause menu's retire `Restart`, the menus' typed choice `RaceChosen`) and not the attract's
// demo or cinematic: the one test the flow and the host's loading screen must agree on.
inline bool waitsForPlayersRace(ScreenExit entered) { return entered == ScreenExit::Restart || entered == ScreenExit::RaceChosen; }

class Flow {
 public:
  // The machine over `screens`, or why they cannot make one (`checkScreens`): the way to make it where a refusal must reach the user in a release build too (the constructor only asserts).
  static core::Outcome<std::unique_ptr<Flow>> make(const Screens& screens, std::uint32_t libraryRandom);
  // `libraryRandom` is the state of the C library's `rand` at the first tick of the first screen.
  Flow(const Screens& screens, std::uint32_t libraryRandom);

  Mode mode() const { return mode_; }
  bool hostRunsRace() const { return mode_ == Mode::Race && screens_.race == nullptr; }   // the host's loop runs the race: the machine is not stepping a screen
  std::uint64_t ticksInMode() const { return ticksInMode_; }   // ticks the current mode has had: 0 on its first tick, before it is stepped
  std::uint64_t ticks() const { return ticks_; }               // ticks stepped since the start, all modes
  ScreenExit entered() const { return entered_; }   // how the screen before the one in front ended (`ScreenContext::entered`)
  std::uint32_t libraryRandom() const { return random_.state; }

  // One tick of the screen in front. In the race there is no screen: the call does nothing. After a demo that the player ended with Start, Start is not seen again until it has been let go (flow.md 5.4: a press
  // that ends the demo is not the title's own).
  void step(const ScreenInput& input);

 private:
  Screens screens_;
  core::LibraryRandomStream random_;
  core::ShakePair shake_;   // the camera path's shake pair, carried from screen to screen as the stream is (`ScreenContext::shake`)
  Mode mode_ = Mode::Logo;
  std::uint64_t ticksInMode_ = 0;
  std::uint64_t ticks_ = 0;
  ScreenExit entered_ = ScreenExit::Next;   // how the screen before the one in front ended (`ScreenContext::entered`)
  HeldMask startMask_;   // Start is held from the tick that ended the demo, and is read as not held until it is let go
};

}  // namespace kamata::flow
