#pragma once
// The two-player race's HUD, first stage (K6 M4, docs/behaviour/hud.md 10): the frame's four rules (`0x218060`), the timer panel (`0x217E78`) and one player's HUD (`0x2538F0` in race mode 6, kind 0x1B), the
// calls of the original in its order, the player's elements `player * 0xE0` rows down. Proved against the generated functions by `v0_hud_layout`.
#include <cstdint>

#include "render/hud/hud_draw.h"
#include "render/hud/hud_layout.h"

namespace kamata::render::hud {

// Appends the calls for `hud.player`'s half of the screen to `out` (the start countdown, which the frame handler draws first, is the caller's).
void layoutTwoPlayerHud(DrawList& out, const view::HudFacts& hud, std::int32_t carCount, const LayoutArt& art);

}  // namespace kamata::render::hud
