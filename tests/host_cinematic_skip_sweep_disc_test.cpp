// Start at every tick of the cinematic over the disc's own plan (the 3,156 ticks of the game's 360 to 3515): see cinematic_skip_sweep.h. Skipped (77) without KAMATA_DISC_FOLDER or KAMATA_DISC_CHD.
#include <cstdio>

#include "assets/game_files.h"
#include "check.h"
#include "disc_env.h"
#include "cinematic_skip_sweep.h"
#include "host/cinematic_plan.h"

int g_failures = 0;

using namespace kamata;

int main() {
  const char* disc = kamata::tests::discFromEnvironment();
  if (disc == nullptr) {
    std::printf("host_cinematic_skip_sweep_disc: skipped, no KAMATA_DISC_FOLDER or KAMATA_DISC_CHD\n");
    return 77;
  }
  auto game = kamata::assets::GameFiles::open(disc);
  if (!game.ok()) {
    std::fprintf(stderr, "%s\n", game.error.c_str());
    return 1;
  }
  const auto plan = kamata::host::cinematicPlanOf(*game.value);
  if (!plan.ok() || !kamata::ui::checkCinematicPlan(plan.value).ok()) {
    std::fprintf(stderr, "the plan: %s\n", plan.ok() ? kamata::ui::checkCinematicPlan(plan.value).error.c_str() : plan.error.c_str());
    return 1;
  }
  const kamata::tests::SweepSummary s = kamata::tests::sweepSkips(plan.value, 97);
  CHECK(s.ticks == 3156);   // 6 set-up ticks and the script's 3,150 (the End step's tick is the last of them): the game's 360 to 3515
  if (g_failures == 0) std::printf("host_cinematic_skip_sweep_disc: all checks passed (%u ticks, %u skips, %u full title runs)\n", s.ticks, s.skipsChecked, s.fullTitleRuns);
  return g_failures == 0 ? 0 : 1;
}
