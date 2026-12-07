#include "career/rules/recorded_start.h"

#include <algorithm>

#include "career/rules/course_kind.h"

namespace kamata::career {

RecordedStart recordedStart(const Record& record, core::RaceMode mode, std::uint32_t grand_prix_class, std::uint32_t round, std::uint32_t course, bool reverse, std::uint32_t variant) {
  RecordedStart out;
  const std::uint32_t kind = course_kind(course, reverse ? 1u : 0u);
  const std::size_t time_class = std::min<std::size_t>(variant, record.time_attack.size() - 1);
  switch (mode) {
    case core::RaceMode::GrandPrix:
      if (grand_prix_class == 0) out.lap = round < record.gp_round_best.size() ? record.gp_round_best[round].best_lap : 0;
      else out.lap = kind < record.gp_course_best.size() ? record.gp_course_best[kind].best_lap : 0;
      break;
    case core::RaceMode::Duel: out.lap = grand_prix_class < record.mode1_best.size() ? record.mode1_best[grand_prix_class].best_lap : 0; break;
    case core::RaceMode::TimeAttack:
      if (kind < kCourseKinds) {
        out.lap = record.time_attack[time_class].best_lap[kind][0].value;
        out.sections = record.time_attack[time_class].lap_sectors[kind];
        out.has_sections = out.lap != 0 && out.sections[0] != 0;
      }
      break;
    case core::RaceMode::FreeRun: out.lap = course < kCourseKinds ? record.time_attack[time_class].best_lap[course][0].value : 0; break;
    case core::RaceMode::TwoPlayers: out.lap = kind < kCourseKinds ? record.time_attack[0].best_lap[kind][0].value : 0; break;   // `0x27FEA0`: class 0's table, by course kind
    case core::RaceMode::PacMan: out.lap = record.mode5_best_lap; break;
    case core::RaceMode::NinetyNineTrial:   // the constant 599999: the host's default
    case core::RaceMode::Demo: break;
  }
  return out;
}

}  // namespace kamata::career
