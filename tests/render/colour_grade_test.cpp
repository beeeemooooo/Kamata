// The cinematic's colour grade (src/render/frontend/colour_grade.h, docs/behaviour/cinematic.md 3.6): the colour words at the blend's ends, the gain's byte steps, the tone curve's table and the off grade.
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "render/frontend/colour_grade.h"

using namespace kamata::render;
namespace view = kamata::view;

namespace {

view::ColourGradeFacts facts(float gain, float blend, float curveA, float curveB) {
  view::ColourGradeFacts f;
  f.on = true;
  f.gain = {gain, gain, gain};
  f.blend = blend;
  f.curveA = curveA;
  f.curveB = curveB;
  return f;
}

void anOffGradeIsOff() { CHECK(!planColourGrade(view::ColourGradeFacts{}).on); }

void theFlashesGoToThePass() {
  view::ColourGradeFacts f = facts(1.0f, 1.0f, 0.0f, 0.0f);
  f.flashAdd = 0.5f;
  f.flashMix = 0.25f;
  const ColourGrade g = planColourGrade(f);
  CHECK(g.flashAdd == 0.5f && g.flashMix == 0.25f);
  CHECK(planColourGrade(facts(1.0f, 1.0f, 0.0f, 0.0f)).flashAdd == 0.0f);
}

void aBlendOfOneKeepsTheChannels() {
  const ColourGrade g = planColourGrade(facts(1.0f, 1.0f, 0.0f, 0.0f));
  CHECK(g.on && !g.curve);
  CHECK(g.mix[0].x == 1.0f && g.mix[0].y == 0.0f && g.mix[0].z == 0.0f);
  CHECK(g.mix[1].x == 0.0f && g.mix[1].y == 1.0f && g.mix[2].z == 1.0f);
  CHECK(gradeCurveByte(g, 77) == 77);   // no curve: the identity
}

void aBlendOfZeroIsTheLuminanceMix() {
  const ColourGrade g = planColourGrade(facts(1.0f, -3.0f, 0.0f, 0.0f));   // clamped to 0
  CHECK(g.mix[0].x == 38.0f / 128.0f && g.mix[0].y == g.mix[0].x && g.mix[0].z == g.mix[0].x);
  CHECK(g.mix[1].x == 75.0f / 128.0f && g.mix[2].z == 15.0f / 128.0f);
}

void theGainCutsTheWordsToBytes() {
  // The cinematic's first record: gain 0.8145, 0.8247, 0.88 and a blend of 0.55. Word 0 lane 0: lerp 38 + (128 - 38) * 0.55 = 87.5 -> 87, times 0.8145 = 70.86 -> 70.
  const ColourGrade g = planColourGrade([] {
    view::ColourGradeFacts f = facts(0.0f, 0.55f, -0.75f, 1.3514f);
    f.gain = {0.8145f, 0.8247f, 0.88f};
    return f;
  }());
  CHECK(g.mix[0].x == 70.0f / 128.0f);
  CHECK(g.curve && g.curveA == 0.25f && g.curveB > 3.35f && g.curveB < 3.36f);
}

void theCurveIsAByteTableThroughTheEnds() {
  const ColourGrade g = planColourGrade(facts(1.0f, 1.0f, -0.75f, 1.3514f));
  CHECK(gradeCurveByte(g, 0) == 0 && gradeCurveByte(g, 255) == 255);
  CHECK(gradeCurveByte(g, 128) > 128);   // this record lifts the middle: s^3 + 0.25 s (1-s)^2 + 3.35 s^2 (1-s) at one half is 0.575
  for (std::uint32_t i = 1; i < 256; ++i) CHECK(gradeCurveByte(g, i) >= gradeCurveByte(g, i - 1));
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runColourGradeUnit() {
  anOffGradeIsOff();
  theFlashesGoToThePass();
  aBlendOfOneKeepsTheChannels();
  aBlendOfZeroIsTheLuminanceMix();
  theGainCutsTheWordsToBytes();
  theCurveIsAByteTableThroughTheEnds();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("colour grade: ok\n");
  return 0;
}
