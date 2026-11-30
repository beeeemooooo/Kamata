#pragma once
// The "Now Loading" screen's picture of one tick, as plain data (docs/behaviour/loading-screen.md 2, 5; D802): what `ui::LoadingScreen` hands to the renderer. Like `TitleFrame`, it holds the arguments of
// the game's draw calls for the tick (`0x245A88(counter)`: its two layers of `0x2443C0`), never a graphics type and never a pointer. `ui` fills it from the counter; `render` reads it and decides what the
// arguments mean (the picture's texels, the additive blend, the filter).
//
// Read by `render::buildLoadingDraw` (docs/behaviour/loading-screen.md 5.5); every change bumps `kLoadingFrameVersion`.
//
// Units. Positions are the original's 640 x 448 screen in pixels (the chip's x, y words are sixteenths of a field pixel about the offset (1728, 1936): `ui` converts them, a field line being two rows);
// texels are the picture's own, in texels (the chip's sixteenths divided out). Alphas are the game's bytes: 0x80 is 1.0. The picture is 4:3 on black behind it.
#include <cstdint>
#include <vector>

namespace kamata::view {

inline constexpr std::uint32_t kLoadingFrameVersion = 2;

enum class LoadingExit : std::uint8_t {
  None,   // the screen goes on
  Demo,   // the load is done and the race's set-up tick has run: the demo follows
  Cinematic,   // the wait for the cinematic ended on this tick, which drew its picture: the cinematic follows, and its own set-up tick is the next (docs/behaviour/loading-screen.md 1.5)
  Back,   // Start cancelled the load: the title follows, as a new one (docs/behaviour/loading-screen.md 4.1)
};

// A piece of a layer (`0x2443C0`): one sprite of the picture's glyphs, from the corner (`x0`, `y0`) to (`x1`, `y1`), reading the picture from (`u0`, `v0`) to (`u1`, `v1`).
struct LoadingPiece {
  float u0 = 0.0f, v0 = 0.0f, u1 = 0.0f, v1 = 0.0f;
  float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
};

// A layer (`0x2443C0` called once by `0x245908`): the pieces whose progress is above their threshold, each with the colour `0x808080` and this alpha.
struct LoadingLayer {
  std::uint8_t alpha = 0;
  std::vector<LoadingPiece> pieces;
};

struct LoadingFrame {
  std::uint32_t tick = 0;      // calls of `LoadingScreen::step` since this wait began, 0 on the first
  std::uint32_t counter = 0;   // the animation's counter (`0x1E30854` after the tick's increment); 0 in the set-up tick, which draws nothing
  bool drawn = false;          // `0x245A88` ran this tick: false on the race's set-up tick (a black picture)
  std::vector<LoadingLayer> layers;   // in the game's order: the layer that is always drawn, then the one that comes and goes
  LoadingExit exit = LoadingExit::None;
  bool done() const { return exit != LoadingExit::None; }
};

}  // namespace kamata::view
