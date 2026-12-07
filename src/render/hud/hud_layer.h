#pragma once
// The race HUD's layout, second stage (docs/behaviour/hud.md 8): the calls of the first stage to quads of the 2D layer (render-layer2d.md), with the art of the kind read at load.
// A sprite becomes one quad of its sheet, placed and cut as the original's sprite routine (`0x252CC0`) places and cuts it (the routine's branch for the two-player race, which moves
// a sprite below the first screen, is not carried: that race is not laid out); the pointer is rectangles on its axis; the calls this program does not draw yet are counted. Colours the
// original takes from its colour table are the art's table words for the ids `hud_layer.cpp` reads and designed ones (ours) for the rest. An art without the whole table is refused. Pure, under the simulation's float rules, no host maths function.
#include <cstddef>
#include <cstdint>
#include <vector>

#include "assets/hud/hud_art.h"
#include "core/outcome.h"
#include "render/frontend/layer2d.h"
#include "render/hud/hud_draw.h"
#include "view/view_facts.h"

namespace kamata::render::hud {

// The id of the texture of sheet `index` of the art: the 2D layer's range, in the order of the art's sheets.
constexpr TextureId hudTextureId(std::size_t index) { return TextureId{static_cast<std::uint32_t>(kFirstHudTexture) + static_cast<std::uint32_t>(index)}; }

// What the second stage left out, by the kind of call, so a missing piece of the picture is a number and not a surprise.
struct HudSkips {
  std::uint32_t uploads = 0;                            // calls not drawn yet (the frames, rules, lines and the box are drawn: hud_shapes.h)
  std::uint32_t maps = 0;                               // the map's markers with no car to stand for (`HudFacts::markers` not shown)
  std::uint32_t spritesWithoutSheet = 0;                                              // sprites the kind has no picture for
};

struct HudLayer {
  Layer2d layer;
  HudSkips skipped;
};

// The layer for `draws` (from `layoutHud`) over `art`; `hud` gives the pointer its revs and light. Fails, saying why, for a sprite index outside the table or a sprite whose picture
// is not in the art (an art that does not hold together). Quad order is the draw order and it is the original's reversed: what the list draws first is on top, a call's quads included (ours, hud.md 9.2).
core::Outcome<HudLayer> toLayer2d(const std::vector<HudDraw>& draws, const assets::HudArt& art, const view::HudFacts& hud);

// The same for a layer of virtual width `width` (at least 640): each call's quads and triangles are moved to the anchor of its element (`anchors`, one a call, from `layoutHudAnchored`): left
// stays, centre moves by half of `width - 640`, right by all of it, a stretched element grows with the width (hud.md 9.12). At 640 the result is the three-argument one's.
core::Outcome<HudLayer> toLayer2d(const std::vector<HudDraw>& draws, const std::vector<Anchor>& anchors, const assets::HudArt& art, const view::HudFacts& hud, float width);

// The whole of the HUD's drawing for one frame: the layout of `hud` for a field of `carCount` cars (`layoutHud`, with the width of the kind's speed digit from `art`) and its quads
// (`toLayer2d`). Fails, saying why, for facts of another HUD kind than the art's, an art with no speed digit for the kind, or any failure of the two steps.
// `aspect` is the output's width over its height: the layer is built for it (width `480 * aspect`, at least 640) so that every element keeps the original's size and margin to the edge it
// belongs to; 4:3 (the default) is the original's picture.
core::Outcome<Layer2d> buildHudLayer(const view::HudFacts& hud, std::int32_t carCount, const assets::HudArt& art, float aspect = 4.0f / 3.0f);

}  // namespace kamata::render::hud
