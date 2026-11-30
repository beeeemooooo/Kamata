#pragma once
// What the opening's layer writers (`menu_intro_layer`) and the ending's (`menu_ending_cards`) share of the graphics chip's space (K8): the screen's place in the chip's coordinates, the conversion of a coordinate
// to the menus' 640 by 448 layer, the vector unit's blend of two colour bytes (`0x242F50`) and the dimming sprite `0x2432F0` over the whole screen. Header only, pure.
#include <algorithm>
#include <cstdint>

#include "render/frontend/layer2d.h"

namespace kamata::render::menu::chip {

// The chip's coordinate of the layer's origin [@ 0x24B248: x + 0x6C00, y + 0x7900, in sixteenths of a pixel]; a row of the chip's field is two layer rows.
inline constexpr std::int32_t kOriginXSixteenths = 0x6C00, kOriginYSixteenths = 0x7900;   // the same, in sixteenths (a chip word)
inline constexpr float kOriginX = static_cast<float>(kOriginXSixteenths) / 16.0f, kOriginY = static_cast<float>(kOriginYSixteenths) / 16.0f;
inline constexpr float kLayerWidth = 640.0f, kLayerHeight = 448.0f;

constexpr float layerX(float sixteenths) { return sixteenths / 16.0f - kOriginX; }
constexpr float layerY(float sixteenths) { return 2.0f * (sixteenths / 16.0f - kOriginY); }

// `0x242F50` for one colour byte: `a + (b - a) * f`, cut toward zero and held between 0 and 255.
inline int blendByte(float f, int from, int to) {
  const float v = static_cast<float>(from) + (static_cast<float>(to) - static_cast<float>(from)) * f;
  return static_cast<int>(std::min(255.0f, std::max(0.0f, v)));
}

// `0x2432F0(slot, alpha, 0)`: a black sprite over the whole screen blended `Cd * (1 - alpha / 128)` (ALPHA_2 0x44): the layer's Alpha, black, at `alpha01` (the game's alpha over 128, at most 1).
inline Quad2d dimQuad(float alpha01) {
  Quad2d q;
  q.width = kLayerWidth;
  q.height = kLayerHeight;
  q.colour = Rgba{0.0f, 0.0f, 0.0f, std::min(alpha01, 1.0f)};
  q.blend = Blend2d::Alpha;
  return q;
}

}  // namespace kamata::render::menu::chip
