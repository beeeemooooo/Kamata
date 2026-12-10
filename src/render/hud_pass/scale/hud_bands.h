#pragma once
// Which rows of the HUD target the 2D layer's resample must draw (docs/behaviour/render-layer2d.md 2.1; ours, K13 performance round 8): a layer of a few flat quads (the attract demo's and the cinematic's two
// black bars) leaves most rows as the pass's clear made them, which is what their resample gives (`hudShownRows`), so the pass draws only the bands below. Pure (no graphics API).
#include <array>
#include <cstddef>
#include <cstdint>

#include "render/frontend/layer2d.h"
#include "render/hud_pass/scale/hud_scale.h"

namespace kamata::render {

// The most bands a resample is cut into (more: the whole target is drawn).
inline constexpr std::size_t kMostHudBands = 4;

// Bands of output rows in rising order that do not meet or touch; `count` of them are used.
struct HudBands {
  std::array<HudRows, kMostHudBands> rows{};
  std::size_t count = 0;
};

// The bands of a `width` x `height` HUD target the resample of `layer` must draw: true and `bands` filled, or false when the whole target is to be drawn: a layer with a triangle or a turned quad (their rows are
// not worked out here), more than 4 x `kMostHudBands` quads, more bands than `kMostHudBands` once touching ones are merged, or bands that cover more than half the target (nothing gained). A layer whose quads reach
// no row gives true with no band.
bool hudResolveBands(const Layer2d& layer, std::uint32_t width, std::uint32_t height, HudBands& bands);

}  // namespace kamata::render
