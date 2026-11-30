// The logo pass's plan on the CPU (src/render/logo_pass/plan): the suites of one test executable (tests/suite_runner.h). Each was its own test until the review of 2026-11-24.
#include "suite_runner.h"

int g_failures = 0;

int runLogoFieldUnit();
int runLogoGlowUnit();

int main() {
  static const kamata::tests::Suite kSuites[] = {
      {"logo_field_unit", runLogoFieldUnit},
      {"logo_glow_unit", runLogoGlowUnit},
  };
  return kamata::tests::runSuites(kSuites);
}
