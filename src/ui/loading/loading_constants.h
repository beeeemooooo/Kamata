#pragma once
// The words of the executable's data section the "Now Loading" screen reads (docs/behaviour/loading-screen.md 3): the ten glyph pieces of `0x2443C0`, the curve of `0x244288` and the three floats of
// `0x245908`. The caller reads them once at load from the user's executable (`assets::readLoadingArt`) and hands them in; the screen keeps no copy of the game's data in the program. The immediates of the
// game's code (the layers' periods and alphas) are constants of the screen's code.
#include <array>
#include <cstdint>

namespace kamata::ui {

inline constexpr std::uint32_t kLoadingPieceCount = 10;
inline constexpr std::uint32_t kLoadingCurveRows = 4;

// A piece as the table holds it (the words are the chip's: sixteenths of a texel and of a pixel).
struct LoadingPieceWords {
  std::int16_t u = 0, v = 0, width = 0, height = 0;
  std::int16_t anchorX = 0, anchorY = 0;
  std::uint16_t centreX = 0, centreY = 0;
  std::int16_t threshold = 0;
};

struct LoadingConstants {
  std::array<LoadingPieceWords, kLoadingPieceCount> pieces{};
  std::array<std::array<float, 4>, kLoadingCurveRows> curve{};   // rows of (scale across, scale down, span, key); the first row is the curve's start and has no key
  float scaleStep = 0.0f, scaleBase = 0.0f, growStep = 0.0f;      // layer A's scale is `t * scaleStep + scaleBase`, layer B's `r * growStep + 1`
};

// What the load of the demo the screen waits for takes, in calls of the game's handler. Both are inputs: the number of animation ticks the load takes (the race's set-up tick follows them), and the last
// counter at which Start still cancels it (the load's step word is below 0x1A: docs/behaviour/loading-screen.md 4.2).
// `forCinematic` is the wait of the title's other turn (docs/behaviour/loading-screen.md 1.5): the same animation for `loadTicks` ticks, no Start cancelling it, and no black tick of its own (the last animation tick ends it:
// the cinematic's own first tick is the next).
struct LoadingTimeline {
  std::uint32_t loadTicks = 0;
  std::uint32_t cancelUntil = 0;
  bool forCinematic = false;
};

}  // namespace kamata::ui
