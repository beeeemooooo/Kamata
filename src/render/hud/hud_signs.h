#pragma once
// The HUD's signs and message line, the part of the layout that changes on its own (docs/behaviour/hud.md 9.5 to 9.7): the message line (WRONG WAY), the first-lap sign (exact) and the other
// signs, the results and the panel behind a sign (designed fallbacks, ours). Each appends its calls to the first stage's list; the layout calls them.
#include <vector>

#include "render/hud/hud_draw.h"
#include "render/hud/hud_layout.h"

namespace kamata::render::hud {

// The message line (`0x255E80`) at the clock `hud.messageShown`; nothing when it is -1.
void layoutMessage(DrawList& out, const view::HudFacts& hud, const LayoutArt& art);

// The banner `hud.banner` names (the first-lap sign exactly, kinds 0 to 3 as fallbacks) and the results' caption when `hud.results` asks for it.
void layoutSigns(DrawList& out, const view::HudFacts& hud, const LayoutArt& art);

}  // namespace kamata::render::hud
