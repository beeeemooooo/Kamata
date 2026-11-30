#pragma once
// The game's screen as every picture of it is measured (docs/behaviour/render-screen.md 2.1; ours): 640 x 448 pixels that are not square, shown 4:3 (as 480 rows of square pixels wide), and drawn at a
// whole multiple of that grid so a pixel of the game's screen is an exact block. The one place of these numbers: the 2D layer (`layer2d.h`), the HUD's scale rule (`hud_scale.h`), the screens' draw
// list (`screen_draw.h`), the Namco logo's (`logo_draw.h`) and the picture resolve read them here. Pure.
#include <cstdint>

namespace kamata::render {

inline constexpr std::uint32_t kGameScreenColumns = 640;
inline constexpr std::uint32_t kGameScreenRows = 448;
// The 640 columns take the width of this many rows of the output: the screen is shown 4:3.
inline constexpr std::uint32_t kGameScreenShownRows = 480;

// The whole multiple of the screen's grid a picture of it is drawn at for an output `outputHeight` high: the smallest whose picture is at least as tall as the output (so the resample to the output only
// ever reduces), and never below 1 (a short output is still drawn at the game's own resolution and reduced).
constexpr std::uint32_t gameScreenScale(std::uint32_t outputHeight) {
  const std::uint32_t scale = (outputHeight + kGameScreenRows - 1) / kGameScreenRows;
  return scale < 1 ? 1 : scale;
}

}  // namespace kamata::render
