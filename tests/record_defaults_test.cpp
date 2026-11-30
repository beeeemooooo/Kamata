// The record the best lap starts from (src/sim/record_defaults.h, docs/behaviour/rules.md 6, register D1100): the class 0 table by round, the other classes' by course group (the direction does not
// matter), nothing for the modes that are not ported or a word that names no entry; and the designed default race starts from it. No disc.
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "host/default_race.h"
#include "sim/record_defaults.h"

int g_failures = 0;

using namespace kamata;
using core::RaceMode;

int main() {
  const std::int32_t rounds[4] = {59765, 78765, 86765, 132765};   // 0'59"765, 1'18"765, 1'26"765, 2'12"765
  for (int round = 0; round < 4; ++round) CHECK(sim::defaultBestLap(RaceMode::GrandPrix, 2, 0, round) == rounds[round]);   // the course does not enter in class 0
  CHECK(sim::defaultBestLap(RaceMode::GrandPrix, 6, 0, 0) == 59765);
  CHECK(!sim::defaultBestLap(RaceMode::GrandPrix, 2, 0, 4) && !sim::defaultBestLap(RaceMode::GrandPrix, 2, 0, -1));

  const std::int32_t groups[7] = {65765, 89765, 56765, 71765, 79765, 121765, 34765};
  for (std::uint32_t group = 0; group < 7; ++group) CHECK(sim::defaultBestLap(RaceMode::GrandPrix, group, 1, 0) == groups[group] && sim::defaultBestLap(RaceMode::GrandPrix, group, 5, 3) == groups[group]);
  CHECK(!sim::defaultBestLap(RaceMode::GrandPrix, 7, 1, 0));

  CHECK(!sim::defaultBestLap(RaceMode::Demo, 2, 0, 0) && !sim::defaultBestLap(RaceMode::TimeAttack, 2, 0, 0));

  const host::RaceStart start = host::defaultRaceStart();
  CHECK(start.config.bestLap == 59765);   // group 2, class 0, round 0
  return g_failures == 0 ? 0 : 1;
}
