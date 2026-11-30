// The HUD's fade (src/render/hud/hud_fade.h): the curve of 20 steps interpolated in hundredths, over the executable's table (the words are those of docs/formats/HUD.md 6), at the edges of
// its three parts: before the start, the first step, a whole step (no interpolation), between steps, the hold, the last position of the rise's curve and the end.
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "render/hud/hud_fade.h"

using namespace kamata;
using namespace kamata::render::hud;

namespace {

const FadeTable kTable = {0, 2, 5, 10, 21, 33, 48, 63, 78, 93, 108, 123, 138, 153, 167, 179, 190, 195, 198, 200};

bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

void theRiseFollowsTheTable() {
  CHECK(fadeRamp(kTable, -1, 30, 90, 120, 128) == 0.0f);   // before the timer starts
  CHECK(fadeRamp(kTable, 0, 30, 90, 120, 128) == 0.0f);    // the first step is 0
  CHECK(near(fadeRamp(kTable, 15, 30, 90, 120, 128), 64.32f));   // 9.5 steps: halfway between 93 and 108 is 100.5, of 200 of 128
  CHECK(fadeRamp(kTable, 5, 19, 50, 100, 200) == 33.0f);         // a whole step (5 of 19): the table's word, no interpolation
  CHECK(near(fadeRamp(kTable, 29, 30, 90, 120, 128), 128.0f * (198 * 64 + 200 * 36) / 20000.0f));   // the last tick before the hold: step 18.37, between 198 and 200
}

void theHoldAndTheFallEndAtTheTableEnd() {
  CHECK(fadeRamp(kTable, 30, 30, 90, 120, 128) == 128.0f);   // the hold starts at the rise's end
  CHECK(fadeRamp(kTable, 89, 30, 90, 120, 128) == 128.0f);   // and lasts to the hold's end (exclusive)
  CHECK(fadeRamp(kTable, 90, 30, 90, 120, 128) == 128.0f);   // the fall starts at the full end of the curve
  CHECK(near(fadeRamp(kTable, 119, 30, 90, 120, 128), 128.0f * 126.0f / 20000.0f));   // one tick from the end: position 1 of 30 (the curve's start)
  CHECK(fadeRamp(kTable, 120, 30, 90, 120, 128) == 0.0f);    // the end and after
  CHECK(fadeRamp(kTable, 500, 30, 90, 120, 128) == 0.0f);
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runHudFadeUnit() {
  theRiseFollowsTheTable();
  theHoldAndTheFallEndAtTheTableEnd();
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
