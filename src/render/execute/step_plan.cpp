#include "render/execute/step_plan.h"

#include "render/execute/execute_layout.h"
#include "render/targets/scene_targets.h"

namespace kamata::render {

namespace {

static_assert(MARK_STENCIL_BIT == kMarkStencilBit, "the shader writes the mark bit the pipelines' stencil state is made of");

// The room the bounds are given for the rounding of the interpolation and of the texture filter, far below the byte the tests compare (1/128).
constexpr float kAlphaSlack = 1.0f / 4096.0f;

// scene.hlsl's `alphaTestPasses` byte of an alpha: 0x80 is one.
unsigned alphaByte(float alpha) { return static_cast<unsigned>((alpha < 0.0f ? 0.0f : alpha > 1.0f ? 1.0f : alpha) * 128.0f + 0.5f); }

// What the alpha test makes of a draw whose alphas are within `alpha`: every pixel passes, every pixel fails, or it depends on the pixel.
enum class Verdict : std::uint8_t { Mixed, AllPass, AllFail };
Verdict verdictOf(const AlphaTestState& test, const AlphaBounds& alpha) {
  if (test.compare == Compare::Never) return Verdict::AllFail;
  const unsigned lo = alphaByte(alpha.lo - kAlphaSlack), hi = alphaByte(alpha.hi + kAlphaSlack), ref = test.reference;
  const auto verdict = [](bool allPass, bool allFail) { return allPass ? Verdict::AllPass : allFail ? Verdict::AllFail : Verdict::Mixed; };
  switch (test.compare) {
    case Compare::Less: return verdict(hi < ref, lo >= ref);
    case Compare::LessEqual: return verdict(hi <= ref, lo > ref);
    case Compare::Greater: return verdict(lo > ref, hi <= ref);
    case Compare::GreaterEqual: return verdict(lo >= ref, hi < ref);
    case Compare::Equal: return verdict(lo == ref && hi == ref, ref < lo || ref > hi);
    case Compare::NotEqual: return verdict(ref < lo || ref > hi, lo == ref && hi == ref);
    case Compare::Never:
    case Compare::Always: break;   // (not asked: `sidesOf`)
  }
  return Verdict::Mixed;
}

// One side of a state's alpha test and whether its step must tell its pixels from the other side's (the shader's discard): not when the bounds say every pixel is of this side.
struct Side {
  StepSide side = StepSide::Whole;
  bool tested = false;
};

// The sides a state draws: all its pixels at once when it has no test that can fail them; otherwise the pixels that pass (when any can) and, where the failure still writes something, the ones that fail.
// With bounds that settle the test, the one side every pixel is of (none: they all fail and a failing pixel writes nothing).
std::array<Side, 2> sidesOf(const AlphaTestState& test, const AlphaBounds* alpha, unsigned& count) {
  count = 0;
  std::array<Side, 2> sides{};
  if (!test.enabled || test.compare == Compare::Always) {
    sides[count++] = {StepSide::Whole, false};
    return sides;
  }
  const Verdict verdict = alpha != nullptr ? verdictOf(test, *alpha) : Verdict::Mixed;
  if (verdict == Verdict::AllPass) {
    sides[count++] = {StepSide::Passing, false};
    return sides;
  }
  const bool settled = verdict == Verdict::AllFail;
  if (test.compare != Compare::Never && !settled) sides[count++] = {StepSide::Passing, true};
  if (test.onFail != AlphaFail::Keep) sides[count++] = {StepSide::Failing, !settled};
  return sides;
}

std::uint32_t pixelsOf(const Side& s) { return !s.tested ? PASS_VARIANT_ALL : s.side == StepSide::Passing ? PASS_VARIANT_PASSING : PASS_VARIANT_FAILING; }

// The band every pixel of a draw is in (scene.hlsl's `high`: alpha at least 127.5/128), when the bounds say: the stencil reference of that band's step. None: it depends on the pixel.
bool bandOf(const AlphaBounds* alpha, std::uint8_t& reference) {
  constexpr float kHigh = 127.5f / 128.0f;
  if (alpha == nullptr) return false;
  if (alpha->lo - kAlphaSlack >= kHigh) reference = kMarkStencilBit;
  else if (alpha->hi + kAlphaSlack < kHigh) reference = 0;
  else return false;
  return true;
}

// Whether the bit a draw leaves in the picture's alpha is the top bit of the alpha it writes (a draw that writes the alpha, does not mark it and does not test the bit).
bool markDependsOnPixel(const OutputState& state) { return state.write.alpha && !state.write.markAlpha && state.markTest == MarkTest::Off; }

// Whether every pixel that fails the alpha test has an alpha below one (the byte below 0x80): a test of "greater" or "at least" a reference below 0x80.
bool failingPixelsAreBelowOne(const AlphaTestState& test) { return (test.compare == Compare::Greater || test.compare == Compare::GreaterEqual) && test.reference < 0x80; }

// The stencil reference of a draw that is not split by band: the bit a test compares with (set: one, clear: zero), the bit a marking draw writes, zero for the pixels below one that fail.
std::uint8_t markReference(const OutputState& state, StepSide side) {
  if (state.markTest != MarkTest::Off) return state.markTest == MarkTest::PassWhereSet ? kMarkStencilBit : 0;
  if (state.write.markAlpha) return kMarkStencilBit;
  return side == StepSide::Failing ? 0 : kMarkStencilBit;  // markDependsOnPixel decides the others; a draw that writes no alpha has no write
}

}  // namespace

// Whether a band pair of `state`'s whole side may be drawn whole and then marked (step_plan.h): nothing but the stencil reference tells its two bands' pixels apart, and the draw's own depth is in the picture after it.
bool wholeThenMark(const OutputState& state) {
  return !state.blend.enabled && state.write.colour && state.depth.write && state.depth.compare == Compare::GreaterEqual;
}

StepPlan planSteps(const OutputState& state, bool stencilFromShader, const AlphaBounds* alpha, bool tiesInPlane) {
  StepPlan plan;
  unsigned sideCount = 0;
  const std::array<Side, 2> sides = sidesOf(state.alphaTest, alpha, sideCount);   // (two sides of at most two steps each: the plan's four)
  for (unsigned i = 0; i < sideCount; ++i) {
    const StepSide side = sides[i].side;
    const std::uint32_t pixels = pixelsOf(sides[i]);
    std::uint8_t band = 0;
    if (markDependsOnPixel(state) && !(side == StepSide::Failing && failingPixelsAreBelowOne(state.alphaTest))) {
      if (bandOf(alpha, band)) {
        plan.step[plan.count++] = {side, pixels, band, false};
      } else if (alpha != nullptr && !tiesInPlane && side == StepSide::Whole && wholeThenMark(state)) {
        plan.step[plan.count++] = {side, pixels, kMarkStencilBit, false};
        plan.step[plan.count++] = {side, pixels | PASS_VARIANT_BAND_LOW, 0, false, true};
      } else if (stencilFromShader) {
        plan.step[plan.count++] = {side, pixels, 0, true};
      } else {
        plan.step[plan.count++] = {side, pixels | PASS_VARIANT_BAND_HIGH, kMarkStencilBit, false};
        plan.step[plan.count++] = {side, pixels | PASS_VARIANT_BAND_LOW, 0, false};
      }
    } else {
      plan.step[plan.count++] = {side, pixels, markReference(state, side), false};
    }
  }
  return plan;
}

}  // namespace kamata::render
