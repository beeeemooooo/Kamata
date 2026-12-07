#pragma once
// What the mode runners (the Duel's, the Time Attack's, the Free Run's, Eat It's and the Grand Prix's) repeat (D1947 3), beside `runner_support`: the select cue, the car select's hand-over, the music the leave
// restores, the number of course kinds the type page offers and the "enter a sub-screen once, then step it" shape of their car and course states. Each function makes the calls the runners made inline, at the sites
// the caller names; the runners keep their own sites, tables and states. The runners' race start result is `machine/race_start.h`.
#include <cstdint>

#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::runner {

inline constexpr std::int32_t kMenuMusicTrack = 4;   // the track the leave goes back to unless it is playing

// The select cue of a runner's first states: the cue counter (`0x1E30858`) counts up each tick and, when it reaches `at` while the state is below `stateBelow`, the head call (`0x2A0898`) and the cue sound
// `soundId` (`0x2A0A50(soundId, 0xFFFF, 3)`) are made at the caller's sites.
struct CueSites {
  Site head;
  Site sound;
};
void selectCue(MenuKit& kit, const CueSites& sites, std::uint32_t soundId, int at, std::uint32_t stateBelow);

// The car select hands over with the flag word 0xB: the runner lays its layout block again (site `layoutSite`, the block's outside word `layoutWord`), clears the flag and restarts the counter.
void finishCarSelect(MenuKit& kit, Site layoutSite, std::size_t layoutWord);

// The results' leave: the music goes back to track 4 unless it is playing (`0x2A...` music query and start at the caller's sites).
void restoreMenuMusic(MenuKit& kit, Site query, Site start);

// The number of course kinds the type page offers (Time Attack's class page, the Free Run's type page): 1, 2 once the record has the second flag, 3 once it has won one of the cars the extra modes give.
std::uint32_t courseKinds(MenuKit& kit);

// A runner's sub-screen is entered once (`entered` is the runner's pool word, cleared whenever the runner is in another state), then stepped each tick: `enter()` on the first tick, then `step()`'s result.
template <class Enter, class Step>
auto stepEntered(std::uint32_t& entered, Enter&& enter, Step&& step) -> decltype(step()) {
  if (entered == 0) {
    enter();
    entered = 1;
  }
  return step();
}

}  // namespace kamata::ui::menu::kit::ext::runner
