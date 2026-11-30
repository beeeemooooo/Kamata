// The pad kernels (src/sim): the driver stage, the readings, the head's schemes and flags: the suites of one test executable (tests/suite_runner.h). Each was its own test until the review of 2026-11-24.
#include "suite_runner.h"

int g_failures = 0;

int runPadDriverUnit();
int runPadInputUnit();
int runPadControlsUnit();

int main() {
  static const kamata::tests::Suite kSuites[] = {
      {"pad_driver_unit", runPadDriverUnit},
      {"pad_input_unit", runPadInputUnit},
      {"pad_controls_unit", runPadControlsUnit},
  };
  return kamata::tests::runSuites(kSuites);
}
