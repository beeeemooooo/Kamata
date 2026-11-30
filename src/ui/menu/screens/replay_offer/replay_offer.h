#pragma once
// Screen RP (docs/behaviour/menus/replay_offer.md): the replay's overlay `0x25F870`, which the replay handler `0x216620` calls once a tick while the Replay plays (the offer itself is the results' REPLAY item,
// R2). A race-side screen: the race's replay screen in `host` steps it over the race, one call a tick, and draws its picture over the race's frame. It reads no pad and makes no sound: what it shows comes from
// the race's words the host lends (`MenuState::race`, `outside_word::kRaceMode`) and its own counter. Ported from the decompile; walk W16 (the analysis replay of K8 R8's three-lap race).
//
// The picture: two letterbox bars (a translucent black fill of 0x30 rows at the top and the bottom, each edged with a white line) that slide in over the first 0x18 ticks while the panel behind the camera
// line grows; then the lap line (the 99 trial: "LAP" and the lap; the others: "LAP n / laps"), "START BUTTON : EXIT" typed a letter every two ticks, the rank (the Grand Prix, the Duel, the 99 trial and
// mode 5) and the camera line ("[ CAMERA : Normal ]" and the other three views of the replay's camera).
#include <array>
#include <cstddef>
#include <cstdint>

#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepReplayOffer(MenuKit& kit, std::size_t row);

namespace replay_offer {

// The screen's own word: the overlay's tick counter (gp - 0x5AA4 = `0x334BCC`), which `0x25F868` sets to 0 when the Replay starts (`0x216408`) and the overlay counts up to 0x50. The host sets it to 0 at the
// Replay's start (`resetCounter`); the test module seeds it from the trace.
inline constexpr std::array<std::uint32_t, 1> kPoolAddresses = {0x334BCC};
enum PoolWord : std::size_t {
  kCounter,   // 0x334BCC
};
inline constexpr std::uint32_t kCounterSlide = 0x18;   // the bars and the panel slide in while the counter is below this
inline constexpr std::uint32_t kCounterLast = 0x50;    // the counter stops here

// What `0x25F868` does: the counter back to 0.
void resetCounter(MenuState& state, std::size_t row);

}  // namespace replay_offer

}  // namespace kamata::ui::menu
