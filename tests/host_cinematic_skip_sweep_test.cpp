// Start at every tick of the cinematic over the made-up plan (no disc): the set-up, each kind of script tick (a shot's first tick, a pre-roll tick, a main tick, a card tick, the tick a shot ends, the End step) and the
// skips' consequences; see cinematic_skip_sweep.h. The disc's plan is host_cinematic_skip_sweep_disc.
#include <cstdio>

#include "check.h"
#include "cinematic_skip_sweep.h"
#include "cinematic_test_plan.h"

int g_failures = 0;

using namespace kamata;

int main() {
  ui::CinematicPlan plan = kamata::tests::makePlan();
  plan.steps.insert(plan.steps.begin(), ui::CinematicStep{ui::CinematicOp::SendChainAlt, 4});   // every step kind: the plan has the other six
  const kamata::tests::SweepSummary s = kamata::tests::sweepSkips(plan, 1);
  CHECK(s.ticks == 18 && s.skipsChecked == 12 + 6 && s.fullTitleRuns == 12);   // 6 set-up ticks, 3 + 4 + 4 script ticks and the End step: 18 ticks, 12 script ticks skipped, the 6 set-up ticks' pairs
  if (g_failures == 0) std::printf("host_cinematic_skip_sweep: all checks passed (%u ticks, %u skips)\n", s.ticks, s.skipsChecked);
  return g_failures == 0 ? 0 : 1;
}
