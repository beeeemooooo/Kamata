#pragma once
// The renderer's reading of the "Now Loading" screen's facts (docs/behaviour/loading-screen.md 5.5; D803): `view::LoadingFrame` holds the arguments of the game's draw calls of one tick (`0x245A88`'s two layers of
// `0x2443C0`); `buildLoadingDraw` turns them into the primitives those calls draw, as a `ScreenDraw`: black, then each layer's pieces added (ALPHA 0x48, `Cs * As + Cd`) with the picture's own alpha times the
// layer's, read with the linear filter and clamped (TEX1 0x60, CLAMP 5: `0x245818`). Pure (no graphics API; built under the simulation's float rules so that the list is the same on both compilers).
//
// The one image the primitives read is the loading screen's picture (`assets::LoadingArt::picture`), image 0.
#include "core/outcome.h"
#include "render/frontend/screen_draw.h"
#include "view/loading_frame.h"

namespace kamata::render {

inline constexpr std::uint32_t kLoadingImage = 0;

// The draw list of one tick. `imageWidth` and `imageHeight` are the picture's size in texels. The set-up tick (nothing drawn) is an empty list: the picture is black.
core::Outcome<ScreenDraw> buildLoadingDraw(const view::LoadingFrame& frame, float imageWidth, float imageHeight);

}  // namespace kamata::render
