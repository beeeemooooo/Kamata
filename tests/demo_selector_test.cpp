// The demo selector (src/sim/demo_selector.h, docs/behaviour/demo-selector.md) over a made-up ramp table (the word of group g, sub s is 10 g + s, so a pick's ramp says which cell it read). The groups and subs are
// the generator's and the code's: with the seed 409 the refill orders the list [3, 0, 1, 5, 2, 6, 4] (the oracle's first four demos: groups 3, 0, 1, 5; subs 0, 1, 0, 1 [measured]; the next three are [derived] from
// the code). Only the seeds 409, 5001 and 47825 give that list (the study's search); another seed gives another. After seven picks the list is refilled.
#include <array>
#include <cstdio>

#include "check.h"
#include "sim/demo_selector.h"

int g_failures = 0;

namespace {

using namespace kamata;

std::array<std::int32_t, sim::kDemoRampGroups * sim::kDemoSubs> table() {
  std::array<std::int32_t, sim::kDemoRampGroups * sim::kDemoSubs> t{};
  for (std::int32_t g = 0; g < 8; ++g)
    for (std::int32_t s = 0; s < 3; ++s) t[static_cast<std::size_t>(g * 3 + s)] = 10 * g + s;
  return t;
}

}  // namespace

int main() {
  sim::DemoSelector selector(table(), 409);
  const std::int32_t groups[7] = {3, 0, 1, 5, 2, 6, 4};
  const std::int32_t subs[7] = {0, 1, 0, 1, 1, 1, 0};
  for (int i = 0; i < 7; ++i) {
    const sim::DemoPick pick = selector.next();
    CHECK(pick.group == groups[i] && pick.sub == subs[i] && pick.ramp == 10 * groups[i] + subs[i]);
  }
  // The refill repeats the list from the same seed (ours), and the sub goes on from where it was: 7 picks advanced it 7 times (mod 3) to 1.
  const sim::DemoPick again = selector.next();
  CHECK(again.group == 3 && again.sub == 1 && again.ramp == 31);   // group 3 with the sub 1: the sub is kept unless it is 2

  sim::DemoSelector other(table(), 410);
  bool same = true;
  for (int i = 0; i < 7; ++i) same = same && other.next().group == groups[i];
  CHECK(!same);   // another seed, another order

  if (g_failures == 0) std::printf("demo_selector_unit: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
