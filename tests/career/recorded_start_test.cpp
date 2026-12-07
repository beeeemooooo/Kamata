// The records a race starts from (`career::recordedStart`, the game's `0x27FCD8`): each mode's table, its index, and the empty table.
#include <cstdio>

#include "career/record.h"
#include "career/rules/recorded_start.h"

namespace {
int g_failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++g_failures; } } while (0)
}  // namespace

int main() {
  using namespace kamata;
  using core::RaceMode;
  career::Record r{};
  r.time_attack[1].best_lap[2 + 7][0].value = 61234;
  r.time_attack[1].lap_sectors[2 + 7] = {1, 2, 3};
  r.time_attack[1].best_lap[2][0].value = 70000;
  r.time_attack[0].best_lap[4 + 7][0].value = 72000;
  r.gp_round_best[1].best_lap = 80000;
  r.gp_course_best[5].best_lap = 90000;
  r.mode1_best[3].best_lap = 95000;
  r.mode5_best_lap = 99000;

  const career::RecordedStart ta = career::recordedStart(r, RaceMode::TimeAttack, 0, 0, 2, true, 1);
  CHECK(ta.lap == 61234 && ta.has_sections && ta.sections[0] == 1 && ta.sections[2] == 3);
  CHECK(career::recordedStart(r, RaceMode::TimeAttack, 0, 0, 2, true, 2).lap == 0);   // class 2's table holds nothing
  CHECK(!career::recordedStart(r, RaceMode::TimeAttack, 0, 0, 2, false, 1).has_sections);   // a lap with no sections
  CHECK(career::recordedStart(r, RaceMode::FreeRun, 0, 0, 2, true, 1).lap == 70000);   // by group, not by direction
  CHECK(career::recordedStart(r, RaceMode::GrandPrix, 0, 1, 2, false, 0).lap == 80000);   // class 0: by round
  CHECK(career::recordedStart(r, RaceMode::GrandPrix, 1, 0, 5, false, 0).lap == 90000);   // the others: by course kind
  CHECK(career::recordedStart(r, RaceMode::Duel, 3, 0, 3, false, 0).lap == 95000);
  CHECK(career::recordedStart(r, RaceMode::PacMan, 4, 0, 2, false, 0).lap == 99000);
  CHECK(career::recordedStart(r, RaceMode::TwoPlayers, 0, 0, 4, true, 1).lap == 72000);   // class 0's table by course kind, whatever the variant
  CHECK(career::recordedStart(r, RaceMode::NinetyNineTrial, 4, 0, 0, false, 0).lap == 0);   // a constant of the host's
  if (g_failures == 0) std::printf("recorded start: ok\n");
  return g_failures == 0 ? 0 : 1;
}
