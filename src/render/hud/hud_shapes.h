#pragma once
// The flat shapes of the race HUD (docs/behaviour/hud-state.md 3): the frames, rule panels, lines and position box the original draws with its own primitive packets (`0x253228`, `0x252E50`,
// `0x253080`, `0x259920`, `0x253410`) as untextured quads of the 2D layer. The geometry and the colours that are constants of those routines are ported as they are (the red bar is (240, 0, 0),
// the dark band is black at alpha 0x4C of 0x80, the thin rules (112, 112, 112)); the one colour the routines take from the colour table (the rule under the lap record) is a designed colour
// (ours). Untextured colours are bytes and reach the screen unchanged (a textured one divides by 128 with the texel). Pure, under the simulation's float rules.
#include "render/frontend/layer2d.h"
#include "render/hud/hud_draw.h"

namespace kamata::render::hud {

// Each appends the call's quads to `layer` in the order the original draws them (the line, then the polygon); `toLayer2d` reverses the whole list, the first drawn on top (hud.md 9.2).
void appendFrame(Layer2d& layer, const draw::Frame& call);   // 0x253228: the "LAP TIME" label's bracket
void appendRows(Layer2d& layer, const draw::Rows& call, bool mirrored = false);     // 0x252E50: a dark band with a rule under it (the lap record and total time labels); in the two-player race the band runs to the left of `x`
void appendLine(Layer2d& layer, const draw::Line& call);     // 0x253080: a lap row's bar and band with a rule under it
void appendStroke(Layer2d& layer, const draw::Stroke& call, const Rgba& colour);   // 0x259920: a thin line of the colour the caller resolved (an untextured colour: bytes, not over 128)
void appendBox(Layer2d& layer, const draw::Box& call, bool twoPlayer = false);       // 0x253410: the dark band behind the position label; in the two-player race it is at the left edge, `call.player * 0xE0` rows down; else `call.player` is not read

}  // namespace kamata::render::hud
