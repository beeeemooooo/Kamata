// The segment kernels (src/sim): the frame of a segment, the place along it, the nearest segment: the suites of one test executable (tests/suite_runner.h). Each was its own test until the review of 2026-11-24.
#include "suite_runner.h"

int g_failures = 0;

int runSegmentFrameUnit();
int runSegmentPlaceUnit();
int runSegmentLocateUnit();

int main() {
  static const kamata::tests::Suite kSuites[] = {
      {"segment_frame_unit", runSegmentFrameUnit},
      {"segment_place_unit", runSegmentPlaceUnit},
      {"segment_locate_unit", runSegmentLocateUnit},
  };
  return kamata::tests::runSuites(kSuites);
}
