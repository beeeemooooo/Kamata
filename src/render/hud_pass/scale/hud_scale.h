#pragma once
// How the 2D layer reaches an output of any size (docs/behaviour/render-layer2d.md 2.1; ours): the layer is drawn at a whole multiple k of its own 640 x 448 grid, so every
// pixel of the game's screen is an exact k x k block (a quad's edges on block borders, a point-sampled texel on a whole block), and that picture is then resampled once to the
// output with a box filter, which is the sharp-bilinear result for block-aligned art: a block border costs one blend across the one output pixel that straddles it, and no source
// pixel is ever skipped, so no seam line can appear at a ratio that is not a whole number. Pure (no graphics API); the shader repeats `boxTaps`.
#include <cstdint>

#include "render/frontend/game_screen.h"

namespace kamata::render {

// The layer's height in its own units: the game's screen (`game_screen.h`, a header of constants: this pure target links nothing for it).
inline constexpr std::uint32_t kHudLayerRows = kGameScreenRows;

// The whole multiple of the layer's height the layer is drawn at: the rule of every picture of the game's screen (`gameScreenScale`).
constexpr std::uint32_t hudLayerScale(std::uint32_t outputHeight) { return gameScreenScale(outputHeight); }

// The layer picture's width in pixels: the layer's virtual width times k, rounded up (a layer built for a 16:9 output is 853.33 units wide).
std::uint32_t hudLayerPictureWidth(float layerWidth, std::uint32_t scale);

// The height the layer is shown at on an output `outputWidth` x `outputHeight` (docs/behaviour/render-layer2d.md 2.1, D202): the output's own, centred in width; but a layer wider than the output's aspect (the 640
// layer on an output narrower than 4:3: a window made tall or narrow) is kept whole and shown at the output's width, letterboxed with bars above and below, not cropped at the sides. An output within a quarter of a percent of the layer's
// aspect (the game's own 597 x 448 frame is 0.06 % under 4:3: under a layer pixel a side hangs over) and a layer built for the output's aspect keep the whole height. The shader repeats this (`hudShownHeight`).
float hudShownHeight(float outputWidth, float outputHeight, float layerWidth);

// The width the layer is shown at on an output `outputWidth` wide, at `shownHeight` (the layer's units are `shownHeight / 480` output pixels each): `layerWidth` units, except that any layer short of the output by under one unit is shown at the output's
// width instead (ours). That is a layer built for the output's aspect, whole units wide (853 for the 853.33 of a 1920 x 1080 output: a stretch of 0.039 %), and equally the 640 layer or picture of the game screen on a
// near-4:3 output (1366 x 1024). The stretch is at most 1 / layerWidth (0.156 % at 640 units), at most half of that for a producer that rounds. Without it the first and last columns were covered by 62 % of a pixel of
// the layer and showed the picture under it through the rest, a one-pixel line at either edge of every full-screen quad. The shader repeats this (`hudShownWidth`).
float hudShownWidth(float outputWidth, float shownHeight, float layerWidth);

// The whole multiple the layer's picture is drawn at on an output `outputWidth` x `outputHeight` for a layer `layerWidth` units wide: `hudLayerScale` of the height it is shown at (`hudShownHeight`), so the
// limiting dimension decides: a tall narrow window, where the layer is shown at the output's width, does not allocate a picture for the output's height nor widen the resample's footprint (K10 B6).
std::uint32_t hudLayerScaleFor(std::uint32_t outputWidth, std::uint32_t outputHeight, float layerWidth);

// Output rows [first, end) of a picture; empty when first == end.
struct HudRows {
  std::uint32_t first = 0, end = 0;
};

// The rows of an output `outputWidth` x `outputHeight` whose resampled pixels can take anything from the layer's rows [`layerTop`, `layerBottom`) (layer units, of a layer `layerWidth` wide): [first, end), clipped to the
// output; empty (first == end) when none can. Two layer rows and two output rows wider than the arithmetic's own (the snapping of a quad's edges moves them by less than a layer row; the footprint of an output pixel is
// under two): a pixel outside takes only texels the layer pass left cleared, and the resample of those is the cleared value itself, so a pass that clears the target need not draw it (K13 performance round 8).
HudRows hudShownRows(float layerTop, float layerBottom, float outputWidth, float outputHeight, float layerWidth);

// The edge a quad's edge at `e` (in layer units) moves to: the edge the pixel-centre rule gives at k = 1, a pixel whose centre lies exactly on it counting as inside (so a
// layer drawn at the game's resolution keeps every edge, except a quad thinner than a pixel that covered no pixel centre: see `hudSnapRect`). Applied to an axis-aligned quad's four edges, it puts them on block borders at any k.
float hudSnapEdge(float e);

// An axis-aligned rectangle of the layer, `x`, `y` its corner and `width`, `height` its size (negative extends left or up, as `Quad2d`).
struct HudRect {
  float x, y, width, height;
};

// The rectangle with every edge snapped. A rectangle that has a size but would snap to none keeps one layer pixel in its direction (a thin rule never vanishes).
HudRect hudSnapRect(const HudRect& rect);

// The most source pixels one output pixel may cover along an axis (`boxTaps` shortens a longer footprint to fit: an output under 70 lines high).
inline constexpr std::uint32_t kMaxBoxTaps = 8;

// One axis of the resample: which source pixels an output pixel covers and how much of it each does.
struct BoxTaps {
  std::int32_t first = 0;                  // the first source pixel
  std::uint32_t count = 0;                 // how many (0: the output pixel covers none of the picture)
  float weight[kMaxBoxTaps] = {};          // the covered length of each over the footprint's whole length; they sum to 1 when the footprint lies inside the picture
};

// The source pixels covered by the footprint [`start`, `start` + `length`) of the output pixel, in source pixels, over a picture `sourceSize` pixels long. The part of the
// footprint outside [0, sourceSize) counts as transparent: it takes weight and gives no pixel, so the edge of a layer shown narrower than the output fades over one output pixel.
BoxTaps hudBoxTaps(float start, float length, float sourceSize);

}  // namespace kamata::render
