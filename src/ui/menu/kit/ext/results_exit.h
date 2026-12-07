#pragma once
// The answers a race-side results screen hands back to R0 (`0x212DA8`'s switch, D1947 / D1948 5): the screen's `MenuResult` code is one of these (the kind is Stay for 1, Exit otherwise). One list for every results
// screen and for the host that reads the answer (`host/game_results.cpp`); the values are the game's and never change.
namespace kamata::ui::menu::kit::ext::results {

inline constexpr int kResultStay = 1;      // the page goes on
inline constexpr int kResultRetry = 2;     // the race again from its set-up
inline constexpr int kResultReplay = 3;    // the race again from its tape, and back to these results
inline constexpr int kResultLeave = 4;     // the menus, where the runner goes on
inline constexpr int kResultNextRound = 5; // the Grand Prix's next round (the standings' NEXT)

}  // namespace kamata::ui::menu::kit::ext::results
