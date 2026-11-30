#pragma once
// The opening cinematic's cards as a screen picture (docs/behaviour/cinematic.md 4.6, 4.7; register D881): the primitives of `view::CinematicFrame::cardPrimitives` (the draws of `0x2456C8`) turned into a `ScreenDraw`, which
// `ScreenPass` draws. Pure: plain data in, plain data out, no graphics API.
//
// A strip becomes quads of two triangles (a strip's triangle (i-2, i-1, i) is drawn when the vertex i kicks; two of them make a quad, a half-kicked pair a quad with a collapsed half), a sprite one quad from its first vertex to its
// second with the colour of the second. A primitive's blend is the game's: `None` draws the colour as it is (the alpha is not read), `Additive` is `Cs * As + Cd`, `Subtractive` `Cd - Cs * As`, `Normal` `(Cs - Cd) * As + Cd`. A textured primitive's colour byte modulates its texel with
// 0x80 as one and may exceed it (the bars' 0xB0); an untextured one is the pixel's own byte over 255 (the chip's Gouraud colour); the alpha is over 0x80 in both. The target holds the result. Pictures are read bilinear and clamped. The picture of `Picture` is image `picture` of the pass
// (`pictures` gives the sizes of the set the pass was made with, which turn a texel into a position in 0 to 1); the bars (`PreviousFrame`) read the picture as drawn so far (`kDrawnScreenImage`; the game's field buffer of 640 x 224 texels, shown whole), and the pass leaves its alpha channel as it was.
#include <cstdint>
#include <span>

#include "core/outcome.h"
#include "render/frontend/screen_draw.h"
#include "render/picture_view.h"
#include "view/cinematic_frame.h"

namespace kamata::render {

// The scissor the game sets for a card (columns 0 to 639, field lines 23 to 204: two screen rows each) and the size of the buffer the bars read.
constexpr float kCardClipTop = 46.0f, kCardClipBottom = 408.0f;
constexpr float kCardBufferWidth = 640.0f, kCardBufferHeight = 224.0f;

// The picture of `frame`'s card. Fails, saying which, for a primitive that names a picture the set does not hold or has no vertices it needs.
core::Outcome<ScreenDraw> cinematicCardDraw(const view::CinematicFrame& frame, std::span<const PictureView> pictures);

}  // namespace kamata::render
