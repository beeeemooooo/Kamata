#pragma once
// The loading animation `0x245A88(counter)` and what it calls (`0x245908` for the layers, `0x2443C0` for a layer's pieces, `0x244288` for a piece's size) as the arguments they are given (docs/behaviour/loading-screen.md
// 2): pure arithmetic of the counter over the screen's constants. Fills the picture's part of `view::LoadingFrame`.
#include <cstdint>

#include "ui/loading/loading_constants.h"
#include "view/loading_frame.h"

namespace kamata::ui {

inline constexpr std::int32_t kLoadingPeriod = 60;            // 0x3C: a layer's counter wraps here
inline constexpr std::int32_t kLoadingGrowOffset = 0x3B;      // the second layer is on from the counter this far before a period's first
inline constexpr std::int32_t kLoadingGrowTicks = 0x28;       // for this many counters of the period
inline constexpr float kLoadingFullProgress = 60.0f;          // the always-drawn layer's progress (0x42700000): every piece is whole

// One layer's pieces (`0x2443C0(progress, scale)`): the pieces whose progress is above their threshold, sized by the curve and placed about their centre scaled by `scale`.
view::LoadingLayer loadingLayer(const LoadingConstants& constants, float progress, float scale, std::uint8_t alpha);

// The picture of the animation counter `counter` (the argument of `0x245A88`, 1 on the first tick of the load): the always-drawn layer, then the second when its remainder is in range.
void fillLoadingPicture(view::LoadingFrame& frame, const LoadingConstants& constants, std::uint32_t counter);

}  // namespace kamata::ui
