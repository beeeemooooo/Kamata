#pragma once
// How the screens that draw the game's sprites place one on the picture (the title's, the loading screen's): a rectangle between two corners with their texels, as a `ScreenQuad`. Pure (no graphics API).
#include "render/frontend/screen_draw.h"

namespace kamata::render {

// A sprite of the chip: a rectangle between two corners given with their texels (`u`, `v` in texels of a picture `width` x `height`), in screen pixels and rows. The chip reads the texture at a pixel's
// corner, not its middle: the texels are moved half a screen pixel so that the picture's own sampling at the middle gives the chip's texel (a sprite drawn one texel a pixel stays sharp). The rectangle
// is cut to the rows `clipTop` to `clipBottom`. Returns false when nothing is left.
struct SpriteCorner {
  float x, y, u, v;
};
bool spriteQuad(ScreenQuad& quad, SpriteCorner a, SpriteCorner b, float width, float height, float clipTop, float clipBottom);

// The colour and alpha of every corner of `quad`.
void setColour(ScreenQuad& quad, float red, float green, float blue, float alpha);

}  // namespace kamata::render
