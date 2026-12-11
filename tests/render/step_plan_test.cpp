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

// The pixel shader without a discard (a tile-based GPU's hidden-surface removal) is for the steps that take every pixel: over every state the fields name, `takesEveryPixel` is exactly "a whole side, no band, no
// stencil reference from the shader", and a state with no alpha test and no band is one such step.
void takesEveryPixelIsTheStepsWithNoDiscard() {
  unsigned whole = 0, other = 0;
  for (const bool cap : {false, true}) {
    for (const bool alphaTest : {false, true}) {
      for (const Compare c : {Compare::Always, Compare::Never, Compare::Greater}) {
        for (const AlphaFail f : {AlphaFail::Keep, AlphaFail::ColourOnly, AlphaFail::DepthOnly, AlphaFail::RgbOnly}) {
          for (const bool alpha : {false, true}) {
            for (const bool mark : {false, true}) {
              for (const MarkTest t : {MarkTest::Off, MarkTest::PassWhereSet, MarkTest::PassWhereClear}) {
                const StepPlan plan = planSteps(stateOf(alphaTest, c, 0x40, f, alpha, mark, t), cap);
                for (unsigned i = 0; i < plan.count; ++i) {
                  const PlannedStep& s = plan.step[i];
                  const bool discards = (s.pixels & (PASS_VARIANT_PASSING | PASS_VARIANT_FAILING | PASS_VARIANT_BAND_HIGH | PASS_VARIANT_BAND_LOW)) != 0;
                  CHECK(takesEveryPixel(s) == (!discards && !s.stencilFromShader));
                  (takesEveryPixel(s) ? whole : other)++;
                }
              }
            }
          }
        }
      }
    }
  }
  CHECK(whole > 0 && other > 0);
  const StepPlan plain = planSteps(stateOf(false, Compare::Always, 0, AlphaFail::Keep, false, false, MarkTest::Off), false);   // no test, no alpha written: one whole step
  CHECK(plain.count == 1 && takesEveryPixel(plain.step[0]));
  const StepPlan banded = planSteps(stateOf(false, Compare::Always, 0, AlphaFail::Keep, true, false, MarkTest::Off), false);   // a band pair: two steps, neither takes every pixel
  CHECK(banded.count == 2 && !takesEveryPixel(banded.step[0]) && !takesEveryPixel(banded.step[1]));
  const StepPlan fromShader = planSteps(stateOf(false, Compare::Always, 0, AlphaFail::Keep, true, false, MarkTest::Off), true);   // the shader that gives the reference is its own
  CHECK(fromShader.count == 1 && !takesEveryPixel(fromShader.step[0]));
}

// ---- with the bounds of the draw's alpha (the items' steps, `makeItemSteps`) -------------------------------------------------------------------------------------------------------------------------------

// Bounds that say nothing settle only a test that never passes, and a band pair of a plain unblended draw becomes "whole, then the mark"; everything else is the plan with no bounds.
void boundsThatSayNothingChangeOnlyWhatNeedsNoBound() {
  const AlphaBounds any;
  unsigned same = 0, never = 0, marked = 0;
  for (const bool test : {false, true})
    for (const Compare compare : {Compare::Never, Compare::Always, Compare::Less, Compare::Equal, Compare::GreaterEqual, Compare::Greater, Compare::NotEqual})
      for (const AlphaFail onFail : {AlphaFail::Keep, AlphaFail::ColourOnly, AlphaFail::DepthOnly, AlphaFail::RgbOnly})
        for (const bool writeAlpha : {false, true})
          for (const bool markAlpha : {false, true})
            for (const MarkTest markTest : {MarkTest::Off, MarkTest::PassWhereSet, MarkTest::PassWhereClear}) {
              const OutputState s = stateOf(test, compare, 0x40, onFail, writeAlpha, markAlpha, markTest);
              const StepPlan plain = planSteps(s, false), bounded = planSteps(s, false, &any);
              const bool neverPasses = test && compare == Compare::Never;
              const bool wholePair = plain.count == 2 && plain.step[0].side == StepSide::Whole && (plain.step[0].pixels & PASS_VARIANT_BAND_HIGH) != 0;
              if (neverPasses) {   // the failing side alone, with no discard of its own (none at all when a failing pixel writes nothing)
                CHECK(bounded.count == (onFail == AlphaFail::Keep ? 0u : plain.count));
                for (unsigned i = 0; i < bounded.count; ++i) CHECK(bounded.step[i].side == StepSide::Failing && (bounded.step[i].pixels & 3u) == PASS_VARIANT_ALL && bounded.step[i].stencilRef == plain.step[i].stencilRef);
                ++never;
              } else if (wholePair) {
                CHECK(bounded.count == 2 && takesEveryPixel(bounded.step[0]) && bounded.step[0].stencilRef == kMarkStencilBit && !bounded.step[0].markOnly);
                CHECK(bounded.step[1].markOnly && bounded.step[1].pixels == PASS_VARIANT_BAND_LOW && bounded.step[1].stencilRef == 0);
                ++marked;
              } else {
                CHECK(bounded == plain);
                ++same;
              }
            }
  CHECK(same > 0 && never > 0 && marked > 0);
}

void aSettledAlphaTestIsOneStepWithNoDiscard() {
  const OutputState race = stateOf(true, Compare::Greater, 0x40, AlphaFail::ColourOnly, false, false, MarkTest::Off);   // the course's test: greater than 0x40, a failing pixel writes its colour
  const AlphaBounds one{1.0f, 1.0f}, faint{0.0f, 25.0f / 255.0f}, mixed{0.2f, 0.8f}, edgeAbove{65.0f / 128.0f, 1.0f}, edgeAt{64.0f / 128.0f, 1.0f};
  const StepPlan allPass = planSteps(race, false, &one), allFail = planSteps(race, false, &faint), both = planSteps(race, false, &mixed);
  CHECK(allPass.count == 1 && allPass.step[0].side == StepSide::Passing && takesEveryPixel(allPass.step[0]));
  CHECK(allFail.count == 1 && allFail.step[0].side == StepSide::Failing && takesEveryPixel(allFail.step[0]));   // the clouds: every texel fails, the failing side's pipeline draws them all
  CHECK(both == planSteps(race, false));
  CHECK(planSteps(race, false, &edgeAbove).count == 1);                                   // the byte 0x41 passes "greater than 0x40"
  CHECK(planSteps(race, false, &edgeAt) == planSteps(race, false));                       // the byte 0x40 does not: not settled
  const OutputState keeps = stateOf(true, Compare::Greater, 0x40, AlphaFail::Keep, false, false, MarkTest::Off);
  CHECK(planSteps(keeps, false, &faint).count == 0);                                      // every pixel fails and a failing pixel writes nothing: no draw
  const OutputState glass = stateOf(true, Compare::Greater, 0, AlphaFail::Keep, false, false, MarkTest::PassWhereClear);   // the window glass's redraw: greater than 0
  const AlphaBounds panorama{7.0f / 255.0f, 1.0f};
  const StepPlan redraw = planSteps(glass, false, &panorama);
  CHECK(redraw.count == 1 && takesEveryPixel(redraw.step[0]) && redraw.step[0].stencilRef == 0);
  // The other compares, each settled both ways and left open.
  const auto count = [](Compare c, std::uint8_t ref, AlphaBounds b) { return planSteps(stateOf(true, c, ref, AlphaFail::ColourOnly, false, false, MarkTest::Off), false, &b); };
  const AlphaBounds low{0.0f, 0.25f}, high{0.75f, 1.0f}, exact{0.5f, 0.5f};
  CHECK(count(Compare::Less, 0x40, low).step[0].side == StepSide::Passing && count(Compare::Less, 0x40, low).count == 1 && count(Compare::Less, 0x40, high).step[0].side == StepSide::Failing);
  CHECK(count(Compare::LessEqual, 0x40, exact).count == 1 && count(Compare::GreaterEqual, 0x40, exact).count == 1 && count(Compare::GreaterEqual, 0x40, low).step[0].side == StepSide::Failing);
  CHECK(count(Compare::Equal, 0x40, exact).step[0].side == StepSide::Passing && count(Compare::Equal, 0x40, high).step[0].side == StepSide::Failing && count(Compare::Equal, 0x40, AlphaBounds{}).count == 2);
  CHECK(count(Compare::NotEqual, 0x40, exact).step[0].side == StepSide::Failing && count(Compare::NotEqual, 0x40, high).step[0].side == StepSide::Passing && count(Compare::NotEqual, 0x40, AlphaBounds{}).count == 2);
}

void aSettledBandIsOneStep() {
  const OutputState base = stateOf(false, Compare::Always, 0, AlphaFail::Keep, true, false, MarkTest::Off);   // a window's base batch: writes the alpha, the mark depends on the pixel
  const AlphaBounds one{1.0f, 1.0f}, below{0.1f, 0.9f}, near{0.1f, 127.48f / 128.0f}, across{0.1f, 1.0f};
  const StepPlan high = planSteps(base, false, &one), low = planSteps(base, false, &below), open = planSteps(base, false, &across);
  CHECK(high.count == 1 && takesEveryPixel(high.step[0]) && high.step[0].stencilRef == kMarkStencilBit);
  CHECK(low.count == 1 && takesEveryPixel(low.step[0]) && low.step[0].stencilRef == 0);
  CHECK(planSteps(base, false, &near).count == 2);   // within the slack of the band's edge: not settled
  CHECK(open.count == 2 && takesEveryPixel(open.step[0]) && open.step[1].markOnly);
  // A draw whose triangles overlap in one plane keeps its pair (two pixels of one depth and of different bands: the whole draw would leave the later one's colour and the mark step clear its mark); what the bounds settle stays settled.
  CHECK(planSteps(base, false, &across, /*tiesInPlane*/ true) == planSteps(base, false));
  CHECK(planSteps(base, false, &one, true) == high && planSteps(base, false, &below, true) == low);
  // Whole-then-mark is only for a draw that replaces the colour and writes the depth under the usual test: a blended one, one that writes no depth, one under another depth test keep the pair.
  OutputState blended = base, noDepth = base, otherTest = base;
  blended.blend.enabled = true;
  noDepth.depth.write = false;
  otherTest.depth.compare = Compare::Always;
  for (const OutputState* s : {&blended, &noDepth, &otherTest}) CHECK(planSteps(*s, false, &across) == planSteps(*s, false));
  // A tested side keeps its pair (the two sides' pixels differ in more than the reference).
  const OutputState tested = stateOf(true, Compare::Greater, 0x40, AlphaFail::ColourOnly, true, false, MarkTest::Off);
  CHECK(planSteps(tested, false, &across) == planSteps(tested, false));
  CHECK(alphaIsOne(one) && !alphaIsOne(across) && !alphaIsOne(AlphaBounds{}));
}

// The items' steps are planned without the stencil from the shader (`ItemStepMaker`, pipelines.cpp) on every device, and an item whose bounds change nothing is drawn with its material's steps, which on a device that lets the
// shader write the reference are the merged plan. The two mix with no change to the picture: with any bounds, either way of the tie, the plan with the cap is the plan without it with each band pair made one step
// (the same pixels and the same reference: `withoutTheCapThePlanIsTheOldOne`'s premise), and the bounds change the plan with the cap exactly when they change the plan without it, so "the bounds change nothing" is
// the same question asked of either plan. What is left is a cost: an item of its own steps that keeps a band pair draws it as two steps where the device could draw one (unmeasured: no adapter of the project's both
// accepts the shader's reference and runs, BASELINES "PC unification").
void theItemStepsMixWithTheCap() {
  const AlphaBounds bounds[] = {AlphaBounds{}, {1.0f, 1.0f}, {0.1f, 0.9f}, {0.1f, 1.0f}, {0.0f, 25.0f / 255.0f}, {0.5f, 0.5f}, {65.0f / 128.0f, 1.0f}};
  unsigned states = 0, changed = 0, merged = 0;
  for (const bool test : {false, true})
    for (const Compare compare : {Compare::Never, Compare::Always, Compare::Less, Compare::Equal, Compare::GreaterEqual, Compare::Greater, Compare::NotEqual})
      for (const std::uint8_t reference : {std::uint8_t{0x40}, std::uint8_t{0x90}})
        for (const AlphaFail onFail : {AlphaFail::Keep, AlphaFail::ColourOnly, AlphaFail::RgbOnly})
          for (const bool writeAlpha : {false, true})
            for (const bool markAlpha : {false, true})
              for (const MarkTest markTest : {MarkTest::Off, MarkTest::PassWhereSet, MarkTest::PassWhereClear})
                for (const bool blended : {false, true}) {
                  OutputState s = stateOf(test, compare, reference, onFail, writeAlpha, markAlpha, markTest);
                  s.blend.enabled = blended;
                  for (const AlphaBounds& b : bounds)
                    for (const bool ties : {false, true}) {
                      const StepPlan off = planSteps(s, false, &b, ties), on = planSteps(s, true, &b, ties);
                      CHECK(stepsOf(on) == pairsMerged(stepsOf(off)));
                      const bool changes = !(off == planSteps(s, false));
                      CHECK(changes == !(on == planSteps(s, true)));
                      changed += changes ? 1 : 0;
                      merged += on.count < off.count ? 1 : 0;
                      ++states;
                    }
                }
  CHECK(states > 0 && changed > 0 && merged > 0);
}

}  // namespace

int main() {
  boundsThatSayNothingChangeOnlyWhatNeedsNoBound();
  aSettledAlphaTestIsOneStepWithNoDiscard();
  aSettledBandIsOneStep();
  withoutTheCapThePlanIsTheOldOne();
  aBandPairIsOneStepWithTheCapAndTwoWithout();
  theStatesWithAConstantReferenceAreTheSameWithTheCap();
  theFailingPixelsBelowOneAreOneStepWithoutTheCap();
  takesEveryPixelIsTheStepsWithNoDiscard();
  theItemStepsMixWithTheCap();
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
