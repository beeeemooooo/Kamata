#include "render/logo_pass/plan/logo_glow.h"

#include <algorithm>
#include <cmath>

namespace kamata::render {

namespace {
constexpr int kMaxChannel = 255;
}

std::uint8_t gameAlphaOfChannel(std::uint8_t channel) { return static_cast<std::uint8_t>((channel * LOGO_ALPHA_ONE + kMaxChannel / 2) / kMaxChannel); }

std::uint8_t channelOfGameAlpha(std::uint32_t alpha) {
  alpha = std::min<std::uint32_t>(alpha, LOGO_ALPHA_ONE);
  return static_cast<std::uint8_t>((alpha * kMaxChannel + LOGO_ALPHA_ONE / 2) / LOGO_ALPHA_ONE);
}

std::uint8_t byteOfUnit(float unit) { return static_cast<std::uint8_t>(std::clamp(std::floor(unit * static_cast<float>(kMaxChannel) + 0.5f), 0.0f, 255.0f)); }

std::uint8_t modulateByte(std::uint8_t texel, std::uint32_t weight) { return static_cast<std::uint8_t>(std::min<std::uint32_t>((texel * weight) >> LOGO_ALPHA_SHIFT, kMaxChannel)); }

bool ambientWeight(float ambient, std::uint32_t& weight) {
  const float scaled = ambient * static_cast<float>(LOGO_ALPHA_ONE);
  const float whole = std::floor(scaled + 0.5f);
  if (!(whole >= 0.0f && whole <= 255.0f) || scaled != whole) return false;
  weight = static_cast<std::uint32_t>(whole);
  return true;
}

GlowTexel foldGlow(const std::array<std::optional<GlowTexel>, kGlowCopies>& taps, std::uint32_t vertexAlpha) {
  int colour[3] = {0, 0, 0};
  int weight = 0;
  for (const std::optional<GlowTexel>& tap : taps) {
    if (!tap) continue;
    weight = std::min<int>(LOGO_ALPHA_ONE, static_cast<int>((tap->alpha * vertexAlpha) >> LOGO_ALPHA_SHIFT));
    const int source[3] = {tap->red, tap->green, tap->blue};
    for (int c = 0; c < 3; ++c) colour[c] = std::clamp(colour[c] + (((source[c] - colour[c]) * weight) >> LOGO_ALPHA_SHIFT), 0, kMaxChannel);   // an arithmetic shift: a negative difference rounds down
  }
  GlowTexel out;
  out.red = static_cast<std::uint8_t>(colour[0]), out.green = static_cast<std::uint8_t>(colour[1]), out.blue = static_cast<std::uint8_t>(colour[2]);
  out.alpha = static_cast<std::uint8_t>(weight);
  return out;
}

}  // namespace kamata::render
