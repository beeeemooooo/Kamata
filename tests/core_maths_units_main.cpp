// The game's maths as plain functions (src/core) and the small kernels of src/sim/kernels.h: the suites of one test executable (tests/suite_runner.h). Each was its own test until the review of 2026-11-24.
#include "suite_runner.h"

int g_failures = 0;

int runVec4Unit();
int runAtanUnit();
int runAtanTableUnit();
int runTrigUnit();
int runLongReductionUnit();
int runSquareRootUnit();
int runKernelsUnit();

int main() {
  static const kamata::tests::Suite kSuites[] = {
      {"vec4_unit", runVec4Unit},
      {"atan_unit", runAtanUnit},
      {"atan_table_unit", runAtanTableUnit},
      {"trig_unit", runTrigUnit},
      {"long_reduction_unit", runLongReductionUnit},
      {"square_root_unit", runSquareRootUnit},
      {"kernels_unit", runKernelsUnit},
  };
  return kamata::tests::runSuites(kSuites);
}
