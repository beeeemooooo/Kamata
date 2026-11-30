// The demo plan (src/host/demo_plan.h, docs/behaviour/demo-selector.md): the rules that make a demo's words from the selector's pick, against the oracle's four demos (group, sub, ramp, cars, seed, wait, the
// load's `srand` and the frame word at the first tick: `local/study-demos/demos.tsv`) and the three that follow [derived]. The ramp words here are made up (10 g + s); the real table is the disc test's.
#include <cstdio>

#include "check.h"
#include "host/demo_plan.h"

int g_failures = 0;

int main() {
  using namespace kamata;
  std::array<std::int32_t, sim::kDemoRampGroups * sim::kDemoSubs> ramps{};
  for (std::int32_t g = 0; g < 8; ++g)
    for (std::int32_t s = 0; s < 3; ++s) ramps[static_cast<std::size_t>(g * 3 + s)] = 10 * g + s;
  host::DemoCars groupCars;
  groupCars.fill(10);
  groupCars[5] = 12;   // the group whose class table counts twelve
  host::DemoPlanner planner(ramps, groupCars);
  struct Want { std::int32_t group, sub, cars; std::uint32_t seed, load, cancel, srandAt, state, frame; };
  const Want want[4] = {
      {3, 0, 10, 186, 144, 76, 78, 4534, 4602},
      {0, 1, 10, 187, 144, 76, 78, 16934, 17002},
      {1, 0, 10, 186, 144, 76, 78, 29334, 29402},
      {5, 1, 12, 187, 149, 86, 88, 41744, 41807},
  };
  for (const Want& w : want) {
    const host::DemoPlan plan = planner.next();
    CHECK(plan.pick.group == w.group && plan.pick.sub == w.sub && plan.cars == w.cars && plan.seed == w.seed);
    CHECK(plan.wait.loadTicks == w.load && plan.wait.cancelUntil == w.cancel && plan.reseedAt == w.srandAt);
  }
  const host::DemoPlan fifth = planner.next();   // [derived] group 2, sub 1; the library state and the frame word are the flow's (`host_attract_timeline`)
  CHECK(fifth.pick.group == 2 && fifth.pick.sub == 1 && fifth.cars == 10 && fifth.seed == 186 && fifth.frameWord == 0);
  if (g_failures == 0) std::printf("host_demo_plan: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
