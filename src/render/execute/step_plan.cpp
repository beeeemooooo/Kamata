#include "render/execute/step_plan.h"

#include "render/execute/execute_layout.h"
#include "render/targets/scene_targets.h"

namespace kamata::render {

namespace {

static_assert(MARK_STENCIL_BIT == kMarkStencilBit, "the shader writes the mark bit the pipelines' stencil state is made of");

// The sides a state draws: all its pixels at once when it has no test that can fail them; otherwise the pixels that pass (when any can) and, where the failure still writes something, the ones that fail.
std::array<StepSide, 2> sidesOf(const AlphaTestState& test, unsigned& count) {
  count = 0;
  std::array<StepSide, 2> sides{};
  if (!test.enabled || test.compare == Compare::Always) {
    sides[count++] = StepSide::Whole;
    return sides;
  }
  if (test.compare != Compare::Never) sides[count++] = StepSide::Passing;
  if (test.onFail != AlphaFail::Keep) sides[count++] = StepSide::Failing;
  return sides;
}

std::uint32_t pixelsOf(StepSide side) { return side == StepSide::Whole ? PASS_VARIANT_ALL : side == StepSide::Passing ? PASS_VARIANT_PASSING : PASS_VARIANT_FAILING; }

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

StepPlan planSteps(const OutputState& state, bool stencilFromShader) {
  StepPlan plan;
  unsigned sideCount = 0;
  const std::array<StepSide, 2> sides = sidesOf(state.alphaTest, sideCount);   // (two sides of at most two steps each: the plan's four)
  for (unsigned i = 0; i < sideCount; ++i) {
    const StepSide side = sides[i];
    const std::uint32_t pixels = pixelsOf(side);
    if (markDependsOnPixel(state) && !(side == StepSide::Failing && failingPixelsAreBelowOne(state.alphaTest))) {
      if (stencilFromShader) {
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
