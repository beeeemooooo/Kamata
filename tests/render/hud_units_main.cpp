// The race HUD's drawing side (src/render/hud), CPU only, disc-free: the suites of one test executable (tests/suite_runner.h). Each was its own test until the review of 2026-11-24.
#include "suite_runner.h"

int g_failures = 0;

int runHudNeedleUnit();
int runHudFadeUnit();
int runHudLayoutUnit();
int runHudLayerUnit();
int runHudCoverageUnit();
int runHudShapesUnit();

int main() {
  static const kamata::tests::Suite kSuites[] = {
      {"hud_needle_unit", runHudNeedleUnit},
      {"hud_fade_unit", runHudFadeUnit},
      {"hud_layout_unit", runHudLayoutUnit},
      {"hud_layer_unit", runHudLayerUnit},
      {"hud_coverage_unit", runHudCoverageUnit},
      {"hud_shapes_unit", runHudShapesUnit},
  };
  return kamata::tests::runSuites(kSuites);
}
