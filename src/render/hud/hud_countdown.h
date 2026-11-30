#pragma once
// The start countdown (`0x256B88`, docs/behaviour/hud.md 9.14): the big 3, 2 and GO and the ring of dashes round them. It is the HUD's, not the scene's: the frame handler calls it while the game's
// frame counter is between 0xB4 and 0x1CE, and it draws with the HUD's own routines, the mesh text `0x259420` (the numerals are glyph meshes in a 3D pose with no perspective, which is what the
// oracle's capture shows at a depth that looks like the scene's) and the ring's strips `0x256828`. This is the layout, the first stage: the calls in the original's order from the clock
// `HudFacts::startClock`. Their geometry is `hud_posed_mesh.h`. Pure, plain float.
#include "render/hud/hud_draw.h"
#include "render/hud/hud_layout.h"

namespace kamata::render::hud {

// The countdown's calls for the tick, first (they are the first thing the frame handler draws, so they end on top of the HUD, hud.md 9.2); nothing when `hud.startClock` is 0. Sets the anchor
// (centred: the numeral and the ring sit about the middle of the screen).
void layoutCountdown(DrawList& out, const view::HudFacts& hud, const LayoutArt& art);

}  // namespace kamata::render::hud
