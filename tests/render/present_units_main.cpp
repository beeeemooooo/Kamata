// Presentation (src/render/present): the pacer, the presenters and the frame log's collector, no device: the suites of one test executable (tests/suite_runner.h). Each was its own test until the review of 2026-11-24.
#include "suite_runner.h"

int g_failures = 0;

int runPresenterUnit();
int runSwapchainPresenterUnit();
int runFrameLogCollectorUnit();
int runPacerUnit();

int main() {
  static const kamata::tests::Suite kSuites[] = {
      {"presenter_unit", runPresenterUnit},
      {"swapchain_presenter_unit", runSwapchainPresenterUnit},
      {"frame_log_collector_unit", runFrameLogCollectorUnit},
      {"pacer_unit", runPacerUnit},
  };
  return kamata::tests::runSuites(kSuites);
}
