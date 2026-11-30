// The post passes' plan on the CPU (src/render/post/plan): the suites of one test executable (tests/suite_runner.h). Each was its own test until the review of 2026-11-24.
#include "suite_runner.h"

int g_failures = 0;

int runPostPlanUnit();
int runResolveInputsUnit();

int main() {
  static const kamata::tests::Suite kSuites[] = {
      {"post_plan_unit", runPostPlanUnit},
      {"resolve_inputs_unit", runResolveInputsUnit},
  };
  return kamata::tests::runSuites(kSuites);
}
