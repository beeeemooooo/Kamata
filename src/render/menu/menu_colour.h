#pragma once
// The game's colour words as the layer's colours, shared by the builder and the race-side helpers. A word is red, green, blue and alpha bytes (byte 0 first) with alpha 0x80 opaque.
#include <algorithm>
#include <cstdint>

#include "render/frontend/layer2d.h"

namespace kamata::render::menu {

// A textured primitive multiplies the texel by the colour with 0x80 as one.
inline Rgba colourOf(std::uint32_t word) {
  constexpr float kFull = 128.0f;
  Rgba c;
  c.red = static_cast<float>(word & 0xFF) / kFull;
  c.green = static_cast<float>((word >> 8) & 0xFF) / kFull;
  c.blue = static_cast<float>((word >> 16) & 0xFF) / kFull;
  c.alpha = std::min(1.0f, static_cast<float>(word >> 24) / kFull);
  return c;
}

// An untextured primitive (a fill, a line) takes its vertex colour as it is: red, green and blue are 8-bit values (`0xCC` is 0.8), only the alpha is on the game's 0x80 scale.
inline Rgba plainColourOf(std::uint32_t word) {
  Rgba c = colourOf(word);
  c.red = static_cast<float>(word & 0xFF) / 255.0f;
  c.green = static_cast<float>((word >> 8) & 0xFF) / 255.0f;
  c.blue = static_cast<float>((word >> 16) & 0xFF) / 255.0f;
  return c;
}

}  // namespace kamata::render::menu
