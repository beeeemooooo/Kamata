#pragma once
// The lap sign and the gain sign (`0x254870` kinds 0 and 1, docs/behaviour/hud.md 9.10): a time in glyph sprites with the rival's team name under it, a blinking arrow, sliding icons and
// dashes, every piece faded by its own ramp over the colour table's alpha. Appends the calls in the original's order.
#include <vector>

#include "render/hud/hud_draw.h"
#include "render/hud/hud_layout.h"

namespace kamata::render::hud {

// Kind 0 (`hud.banner.kind == view::kBannerLap`) or 1 (`view::kBannerGain`) at `hud.banner.timer`, the time `hud.banner.value` (milliseconds, its magnitude). Returns whether the sign is shown
// (the timer has reached its start): nothing is appended for another kind or before it, and the caller then draws no panel behind it.
bool layoutTimeSign(DrawList& out, const view::HudFacts& hud, const LayoutArt& art);

}  // namespace kamata::render::hud
