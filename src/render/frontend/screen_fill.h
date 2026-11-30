#pragma once
// How a letterboxed picture of the game's screen fills an output wider than 4:3 (ours; playtest 1.2, the opening cinematic): the game draws its shots between two black bars, and on a wide output the picture is
// enlarged about a line of the band between them, so that the band grows to the output's height and its proportions are kept. The enlargement grows with the output's width from 1 at 4:3 (the game's picture,
// bars and all) to the band's whole height (a zoom of 448 over the band's lines, about 1.244 for the cinematic) at an output as wide as the band (an aspect of about 1.66, so 16:9 is filled), and the line it is made about moves with it from the
// screen's middle to the band's. Past that width the picture is the band filling the height and the projection's horizontal-plus rule shows more at the sides; under it the sides of the game's 4:3 width are
// cropped as the bars leave. One rule for the three places that draw the cinematic: the 3D projection (`Settings::fill`), its 2D layers (`fillScreenX`, `fillScreenY`) and its cards' picture (`PictureResolve`).
// Pure.
#include <algorithm>
#include <cstdint>

#include "render/frontend/game_screen.h"

namespace kamata::render {

struct ScreenFill {
  float zoom = 1.0f;                                                // how many times the game's screen is enlarged
  float centreLine = static_cast<float>(kGameScreenRows) * 0.5f;    // the line of the game's 448 that is at the output's middle
  friend bool operator==(const ScreenFill&, const ScreenFill&) = default;
};

// The aspect at which the game's screen is shown whole (640 columns as 480 rows): no enlargement at or under it.
inline constexpr float kGameScreenAspect = static_cast<float>(kGameScreenColumns) / static_cast<float>(kGameScreenShownRows);

// The fill of an output of `aspect` for a band from line `bandTop` to `bandBottom` of the 448 (0 <= top < bottom <= 448).
constexpr ScreenFill letterboxFill(float aspect, float bandTop, float bandBottom) {
  const float rows = static_cast<float>(kGameScreenRows);
  const float most = rows / (bandBottom - bandTop);
  if (!(aspect > kGameScreenAspect) || !(most > 1.0f)) return {};
  const float zoom = std::min(aspect / kGameScreenAspect, most);
  const float toward = (zoom - 1.0f) / (most - 1.0f);   // 0 at 4:3, 1 when the band fills the height
  const float middle = rows * 0.5f;
  return {zoom, middle + ((bandTop + bandBottom) * 0.5f - middle) * toward};
}

// The same for an output `width` x `height` in pixels; none for an empty output.
constexpr ScreenFill letterboxFillOf(std::uint32_t width, std::uint32_t height, float bandTop, float bandBottom) {
  if (width == 0 || height == 0) return {};
  return letterboxFill(static_cast<float>(width) / static_cast<float>(height), bandTop, bandBottom);
}

// Where a point of the game's screen (`x` of its 640 columns, `y` of its 448 lines) is in a 2D layer of `layerWidth` (layer2d.h: 448 high, the columns centred): enlarged about the screen's middle column and
// `fill.centreLine`, which go to the layer's middle.
constexpr float fillScreenX(const ScreenFill& fill, float layerWidth, float x) { return layerWidth * 0.5f + (x - static_cast<float>(kGameScreenColumns) * 0.5f) * fill.zoom; }
constexpr float fillScreenY(const ScreenFill& fill, float y) { return static_cast<float>(kGameScreenRows) * 0.5f + (y - fill.centreLine) * fill.zoom; }

}  // namespace kamata::render
