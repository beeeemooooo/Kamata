#pragma once
// The logo's glow decays by whole levels (docs/behaviour/render-logo.md 2, D505). The game lays nine copies of the field before this one over the picture, one after another, each keeping
// `floor(difference * weight / 128)` of the difference to the copy; the glow feeds itself every field, so the rounding of nine copies decides how much of the plate survives (a blend rounded to the nearest
// keeps 1.5 to 1.9 times as much by the time the plate has turned flat: measured by A/B, D505). This is a rule of this effect only, not a model of the machine: no other blend of the logo follows it. When the
// glow is drawn the picture is black everywhere (the clear, and the base list's black plate), so its result is a pure function of the previous picture: this is that function, one pixel at a time, and the
// conversions between the picture's channels and the game's units that the shader (`shaders/logo_glow.hlsl`) repeats. The checks of the `logo_glow_unit` suite (ctest `logo_field_unit`) are worked by hand; `render_logo_pass_gpu` compares the GPU's
// pixels with this exactly.
#include <array>
#include <cstdint>
#include <optional>

#include "render/frontend/logo_draw.h"
#include "render/logo_pass/logo_layout.h"

namespace kamata::render {

static_assert(LOGO_ALPHA_ONE == kLogoAlphaOne && LOGO_ALPHA_ONE == (1 << LOGO_ALPHA_SHIFT), "the game's alpha one is stated once, in logo_layout.h");

// A copy's offset in field pixels, from `LOGO_GLOW_OFFSETS`.
struct GlowOffset {
  int x, y;
};
inline constexpr std::size_t kGlowCopies = LOGO_GLOW_COPIES;
inline constexpr std::array<GlowOffset, kGlowCopies> kGlowOffsets = [] {
  constexpr int raw[2 * kGlowCopies] = LOGO_GLOW_OFFSETS;
  std::array<GlowOffset, kGlowCopies> out{};
  for (std::size_t i = 0; i < kGlowCopies; ++i) out[i] = {raw[2 * i], raw[2 * i + 1]};
  return out;
}();

// A texel of the previous picture or a pixel of the glow: the colour bytes and the alpha in the game's units (0x80 is one).
struct GlowTexel {
  std::uint8_t red = 0, green = 0, blue = 0, alpha = 0;
  bool operator==(const GlowTexel&) const = default;
};

// The picture's alpha channel holds the game's 0x80 as 255 (a straight RGBA8 picture): the game's alpha of a channel byte, rounded to the nearest, and the channel byte of a game alpha (0 to 0x80). They are
// inverse to each other over 0 to 0x80.
std::uint8_t gameAlphaOfChannel(std::uint8_t channel);
std::uint8_t channelOfGameAlpha(std::uint32_t alpha);
// A colour or alpha a shader wrote as a float in 0 to 1 is the byte nearest to it.
std::uint8_t byteOfUnit(float unit);

// `texel * weight >> 7`: a texel byte multiplied by a vertex colour of `weight` over 0x80 and rounded down (the plate's environment term at the ambient weight, D505).
std::uint8_t modulateByte(std::uint8_t texel, std::uint32_t weight);
// The ambient colour as a weight over 0x80: true when `ambient * 128` is a whole number of at most 255, which the environment term's rounding needs.
bool ambientWeight(float ambient, std::uint32_t& weight);

// The pixel the nine copies leave, from `taps[k]`: the texel copy k reads at this pixel, or nothing when the copy's rectangle does not cover it (a copy is a whole field shifted, so at the picture's edge some
// do not; at least four cover every pixel of the picture, so the pass never sees all nine uncovered). `vertexAlpha` is the copies' vertex alpha byte (the game's glow alpha). Each copy weighs by
// `texel alpha * vertexAlpha >> 7` (held at one) and writes that weight as the pixel's alpha; a pixel no copy covers is black with alpha 0.
GlowTexel foldGlow(const std::array<std::optional<GlowTexel>, kGlowCopies>& taps, std::uint32_t vertexAlpha);

}  // namespace kamata::render
