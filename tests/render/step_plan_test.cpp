// The steps a pass state is drawn with (src/render/execute/step_plan.h; K10 draw steps). Without the device's stencil-from-shader support the plan is what the executor always made (the old algorithm is kept here and
// compared over every state the fields name); with it, each band pair is one step whose pixel shader writes the reference and nothing else changes. No device.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "check.h"
#include "render/execute/execute_layout.h"
#include "render/execute/step_plan.h"
#include "render/targets/scene_targets.h"

using namespace kamata::render;

int g_failures = 0;

namespace {

// ---- the plan the executor made before the cap existed (pipelines.cpp of 3fbbfeab, kept as it was) ----------------------------------------------------------------------------------------------------

std::vector<StepSide> oldSides(const AlphaTestState& test) {
  if (!test.enabled || test.compare == Compare::Always) return {StepSide::Whole};
  std::vector<StepSide> v;
  if (test.compare != Compare::Never) v.push_back(StepSide::Passing);
  if (test.onFail != AlphaFail::Keep) v.push_back(StepSide::Failing);
  return v;
}

bool oldMarkDependsOnPixel(const OutputState& s) { return s.write.alpha && !s.write.markAlpha && s.markTest == MarkTest::Off; }
bool oldFailingBelowOne(const AlphaTestState& t) { return (t.compare == Compare::Greater || t.compare == Compare::GreaterEqual) && t.reference < 0x80; }

std::uint8_t oldReference(const OutputState& s, StepSide side) {
  if (s.markTest != MarkTest::Off) return s.markTest == MarkTest::PassWhereSet ? 0x80 : 0;
  if (s.write.markAlpha) return 0x80;
  return side == StepSide::Failing ? 0 : 0x80;
}

std::vector<PlannedStep> oldPlan(const OutputState& s) {
  std::vector<PlannedStep> out;
  for (const StepSide side : oldSides(s.alphaTest)) {
    const std::uint32_t pixels = side == StepSide::Whole ? PASS_VARIANT_ALL : side == StepSide::Passing ? PASS_VARIANT_PASSING : PASS_VARIANT_FAILING;
    if (oldMarkDependsOnPixel(s) && !(side == StepSide::Failing && oldFailingBelowOne(s.alphaTest))) {
      out.push_back({side, pixels | PASS_VARIANT_BAND_HIGH, 0x80, false});
      out.push_back({side, pixels | PASS_VARIANT_BAND_LOW, 0, false});
    } else {
      out.push_back({side, pixels, oldReference(s, side), false});
    }
  }
  return out;
}

std::vector<PlannedStep> stepsOf(const StepPlan& plan) { return std::vector<PlannedStep>(plan.step.begin(), plan.step.begin() + plan.count); }

// The old plan with each band pair made one step that gives the reference itself: what the cap is to change, and nothing else.
std::vector<PlannedStep> pairsMerged(const std::vector<PlannedStep>& old) {
  std::vector<PlannedStep> out;
  for (std::size_t i = 0; i < old.size(); ++i) {
    if ((old[i].pixels & PASS_VARIANT_BAND_HIGH) != 0) {
      CHECK(i + 1 < old.size() && (old[i + 1].pixels & PASS_VARIANT_BAND_LOW) != 0 && old[i + 1].side == old[i].side);   // a high half is followed by its low half
      out.push_back({old[i].side, old[i].pixels & ~std::uint32_t{PASS_VARIANT_BAND_HIGH}, 0, true});
      ++i;
    } else {
      out.push_back(old[i]);
    }
  }
  return out;
}

OutputState stateOf(bool alphaTest, Compare compare, std::uint8_t reference, AlphaFail onFail, bool writeAlpha, bool markAlpha, MarkTest markTest) {
  OutputState s;
  s.alphaTest.enabled = alphaTest;
  s.alphaTest.compare = compare;
  s.alphaTest.reference = reference;
  s.alphaTest.onFail = onFail;
  s.write.alpha = writeAlpha;
  s.write.markAlpha = markAlpha;
  s.markTest = markTest;
  return s;
}

void withoutTheCapThePlanIsTheOldOne() {
  std::uint64_t states = 0;
  for (const bool test : {false, true})
    for (const Compare compare : {Compare::Never, Compare::Always, Compare::Less, Compare::LessEqual, Compare::Equal, Compare::GreaterEqual, Compare::Greater, Compare::NotEqual})
      for (const std::uint8_t reference : {std::uint8_t{0x10}, std::uint8_t{0x7F}, std::uint8_t{0x80}, std::uint8_t{0x90}})
        for (const AlphaFail onFail : {AlphaFail::Keep, AlphaFail::ColourOnly, AlphaFail::DepthOnly, AlphaFail::RgbOnly})
          for (const bool writeAlpha : {false, true})
            for (const bool markAlpha : {false, true})
              for (const MarkTest markTest : {MarkTest::Off, MarkTest::PassWhereSet, MarkTest::PassWhereClear}) {
                const OutputState s = stateOf(test, compare, reference, onFail, writeAlpha, markAlpha, markTest);
                const std::vector<PlannedStep> old = oldPlan(s);
                CHECK(stepsOf(planSteps(s, false)) == old);
                CHECK(stepsOf(planSteps(s, true)) == pairsMerged(old));
                CHECK(planSteps(s, false).count <= 4 && planSteps(s, true).count <= planSteps(s, false).count);
                ++states;
              }
  CHECK(states == 2 * 8 * 4 * 4 * 2 * 2 * 3);
}

void aBandPairIsOneStepWithTheCapAndTwoWithout() {
  const OutputState plain = stateOf(false, Compare::Always, 0, AlphaFail::Keep, true, false, MarkTest::Off);   // writes the alpha, does not mark it: the mark depends on the pixel
  const StepPlan two = planSteps(plain, false), one = planSteps(plain, true);
  CHECK(two.count == 2 && two.step[0].pixels == (PASS_VARIANT_ALL | PASS_VARIANT_BAND_HIGH) && two.step[0].stencilRef == kMarkStencilBit && !two.step[0].stencilFromShader);
  CHECK(two.step[1].pixels == (PASS_VARIANT_ALL | PASS_VARIANT_BAND_LOW) && two.step[1].stencilRef == 0);
  CHECK(one.count == 1 && one.step[0].pixels == PASS_VARIANT_ALL && one.step[0].stencilFromShader && one.step[0].stencilRef == 0);   // neither band: the shader gives the reference
}

void theStatesWithAConstantReferenceAreTheSameWithTheCap() {
  const OutputState marks = stateOf(false, Compare::Always, 0, AlphaFail::Keep, true, true, MarkTest::Off);   // a draw that marks: reference 0x80
  const OutputState testsSet = stateOf(false, Compare::Always, 0, AlphaFail::Keep, true, true, MarkTest::PassWhereSet);
  const OutputState testsClear = stateOf(false, Compare::Always, 0, AlphaFail::Keep, true, true, MarkTest::PassWhereClear);
  const OutputState noAlpha = stateOf(false, Compare::Always, 0, AlphaFail::Keep, false, false, MarkTest::Off);
  for (const OutputState* s : {&marks, &testsSet, &testsClear, &noAlpha}) CHECK(planSteps(*s, true) == planSteps(*s, false) && planSteps(*s, true).count == 1 && !planSteps(*s, true).step[0].stencilFromShader);
  CHECK(planSteps(marks, true).step[0].stencilRef == 0x80 && planSteps(testsSet, true).step[0].stencilRef == 0x80 && planSteps(testsClear, true).step[0].stencilRef == 0);
}

void theFailingPixelsBelowOneAreOneStepWithoutTheCap() {
  const OutputState s = stateOf(true, Compare::Greater, 0x10, AlphaFail::ColourOnly, true, false, MarkTest::Off);   // what fails has an alpha below one: reference 0 for all of them
  const StepPlan off = planSteps(s, false), on = planSteps(s, true);
  CHECK(off.count == 3 && off.step[2].side == StepSide::Failing && off.step[2].stencilRef == 0 && off.step[2].pixels == PASS_VARIANT_FAILING);   // the passing pair, then the one failing step
  CHECK(on.count == 2 && on.step[0].side == StepSide::Passing && on.step[0].stencilFromShader && on.step[1].side == StepSide::Failing && !on.step[1].stencilFromShader && on.step[1].stencilRef == 0);
  const OutputState high = stateOf(true, Compare::Greater, 0x90, AlphaFail::ColourOnly, true, false, MarkTest::Off);   // what fails may be above one: a pair too
  CHECK(planSteps(high, false).count == 4 && planSteps(high, true).count == 2 && planSteps(high, true).step[1].stencilFromShader);
}

}  // namespace

int main() {
  withoutTheCapThePlanIsTheOldOne();
  aBandPairIsOneStepWithTheCapAndTwoWithout();
  theStatesWithAConstantReferenceAreTheSameWithTheCap();
  theFailingPixelsBelowOneAreOneStepWithoutTheCap();
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
