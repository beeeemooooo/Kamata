#pragma once
// The second stage of the start countdown's two calls (docs/behaviour/hud.md 9.14): a posed string of glyph meshes (`0x259420` through `0x2589B8` with a pose) and a dash of the ring (`0x256828`)
// as triangles of the 2D layer. Pure, plain float.
#include <array>

#include "assets/hud/hud_message.h"
#include "render/frontend/layer2d.h"
#include "render/hud/hud_draw.h"

namespace kamata::render::hud {

// A posed string as triangles: each glyph of `font` placed by the call's pose at the cursor, which then moves by the advances (`colour` is every vertex's). The call's characters are the
// caller's to check (`meshTextError`).
void appendPosedText(Layer2d& layer, const assets::HudMeshFont& font, const draw::PosedText& call, const Rgba& colour);

// A dash of the ring as triangles: three strips (two triangles each) at the three layers' places. The layer reverses its triangle list (the first thing drawn is on top, hud.md 9.2), so the call
// adds the light layer first and the shadow last.
void appendDash(Layer2d& layer, const assets::HudCountdown& countdown, const draw::Dash& call, const std::array<Rgba, 3>& colours);

}  // namespace kamata::render::hud
