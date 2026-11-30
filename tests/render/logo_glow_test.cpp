// The glow's rule (src/render/logo_pass/plan/logo_glow.h): nine copies laid over one after another, each keeping `floor(difference * weight / 128)`, and the conversions the shader repeats. What each check
// protects is stated at it; the numbers are worked by hand.
#include <array>
#include <cstdint>
#include <cstdio>
#include <optional>

#include "check.h"
#include "render/logo_pass/plan/logo_glow.h"

using namespace kamata::render;

namespace {

std::array<std::optional<GlowTexel>, kGlowCopies> all(const GlowTexel& texel) {
  std::array<std::optional<GlowTexel>, kGlowCopies> taps{};
  taps.fill(texel);
  return taps;
}

void order() {
  // The game's order, read from the GS stream (sprites 479 to 487 of the model's field): x from +1 to -1 and, within each x, y from +1 to -1. The bytes are rounded after every copy, so the order is part of the result.
  CHECK(kGlowOffsets[0].x == 1 && kGlowOffsets[0].y == 1 && kGlowOffsets[1].x == 1 && kGlowOffsets[1].y == 0 && kGlowOffsets[2].x == 1 && kGlowOffsets[2].y == -1);
  CHECK(kGlowOffsets[3].x == 0 && kGlowOffsets[3].y == 1 && kGlowOffsets[4].x == 0 && kGlowOffsets[4].y == 0 && kGlowOffsets[8].x == -1 && kGlowOffsets[8].y == -1);
  int seen = 0;
  for (const GlowOffset& o : kGlowOffsets) seen += (o.x + 1) * 3 + (o.y + 1) + 1;
  CHECK(seen == 45);   // each of the nine offsets once
  CHECK(kGlowCopies == 9 && LOGO_ALPHA_ONE == 0x80);
}

void conversions() {
  // The picture's alpha channel holds 0x80 as 255: the game's alpha of a byte and the byte of a game alpha are inverse over 0 to 0x80, and 0 and one are exact.
  CHECK(gameAlphaOfChannel(0) == 0 && gameAlphaOfChannel(255) == 0x80 && channelOfGameAlpha(0) == 0 && channelOfGameAlpha(0x80) == 255);
  for (std::uint32_t a = 0; a <= 0x80; ++a) CHECK(gameAlphaOfChannel(channelOfGameAlpha(a)) == a);
  CHECK(channelOfGameAlpha(32) == 64 && channelOfGameAlpha(0x40) == 128 && channelOfGameAlpha(1000) == 255);   // 63.75 rounds to 64, the tie 127.5 up, and a larger alpha is held at one
  // A float a shader wrote is the byte nearest it.
  CHECK(byteOfUnit(0.0f) == 0 && byteOfUnit(1.0f) == 255 && byteOfUnit(64.0f / 255.0f) == 64 && byteOfUnit(1.5f) == 255 && byteOfUnit(-1.0f) == 0);
  // The environment term: the texel times the ambient weight (a quarter is 32) rounded down.
  CHECK(modulateByte(255, 32) == 63 && modulateByte(7, 32) == 1 && modulateByte(3, 32) == 0 && modulateByte(200, 128) == 200);
  // The ambient must be a whole weight for that to be the game's: a quarter is, 0.3 is not, and one over 255 weights is refused.
  std::uint32_t weight = 0;
  CHECK(ambientWeight(0.25f, weight) && weight == 32 && ambientWeight(1.0f, weight) && weight == 128);
  CHECK(!ambientWeight(0.3f, weight) && !ambientWeight(-0.25f, weight) && !ambientWeight(3.0f, weight));
}

void whole() {
  // A copy weighed by one replaces what is under it: the opaque texel comes out as it is, with the alpha of the weight (one: 0x80).
  const GlowTexel opaque{200, 100, 50, 0x80};
  const GlowTexel out = foldGlow(all(opaque), 0x80);
  CHECK(out.red == 200 && out.green == 100 && out.blue == 50 && out.alpha == 0x80);
  // The weight is the picture's alpha times the vertex alpha over 0x80 and is held at one: an alpha of 255 weighs no more than 0x80.
  CHECK(foldGlow(all(opaque), 255).alpha == 0x80);
  // A picture with no alpha leaves black and alpha 0, which is what the cleared picture's outside is.
  CHECK(foldGlow(all(GlowTexel{200, 100, 50, 0}), 0x80).red == 0);
}

void roundsDown() {
  // The vertex alpha of the game's glow is 32 (a quarter). Nine copies of a 40 at a quarter: 10, 17, 22, 26, 29, 31, 33, 34, 35. Done in floats the nine copies keep 40 * (1 - 0.75^9) = 37.0: the chip's
  // shift loses two levels, which is what keeps the plate from growing as bright as a float blend would.
  const GlowTexel dim{40, 40, 40, 0x80};
  const GlowTexel out = foldGlow(all(dim), 32);
  CHECK(out.red == 35 && out.green == 35 && out.blue == 35);
  CHECK(out.alpha == 32);   // the last copy's weight: 0x80 * 32 >> 7
  // A negative difference rounds down too (an arithmetic shift): 200 laid over by a copy of 199 at a half keeps 199, not 200 (a truncation towards zero, or a rounding to the nearest, would give 200).
  const GlowTexel high{200, 200, 200, 0x80}, low{199, 199, 199, 0x40};
  std::array<std::optional<GlowTexel>, kGlowCopies> taps{};
  taps[0] = high;
  taps[1] = low;
  CHECK(foldGlow(taps, 0x80).red == 199);
  // A bigger share (the picture's alpha 0x30 of a vertex alpha 0x80, nine copies): 96 comes out 93 where the float reading, 94.6, would round to 95.
  CHECK(foldGlow(all(GlowTexel{96, 96, 96, 0x30}), 0x80).red == 93);
}

void edges() {
  // A copy that does not cover the pixel does not touch it; only the covering copies are laid over, in their order, and the alpha is the last of them.
  const GlowTexel texel{80, 80, 80, 0x80};
  std::array<std::optional<GlowTexel>, kGlowCopies> taps{};
  taps[8] = texel;   // the last copy alone, at a quarter
  const GlowTexel out = foldGlow(taps, 32);
  CHECK(out.red == 20 && out.alpha == 32);
  const GlowTexel none = foldGlow(std::array<std::optional<GlowTexel>, kGlowCopies>{}, 32);
  CHECK(none.red == 0 && none.alpha == 0);
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runLogoGlowUnit() {
  order();
  conversions();
  whole();
  roundsDown();
  edges();
  if (g_failures != 0) {
    std::printf("logo_glow_unit: %d checks failed\n", g_failures);
    return 1;
  }
  std::printf("logo_glow_unit: ok\n");
  return 0;
}
