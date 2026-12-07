#include "career/rules/history.h"

#include "career/rules/course_kind.h"

namespace kamata::career {

std::uint32_t history_time_word(std::uint32_t race_kind, std::uint32_t kind5_sub, std::uint32_t kind4_value, std::uint32_t shared_value) {
  if (race_kind == 4) return kind4_value;
  if (race_kind == 5 && kind5_sub != 4) return 0;
  return shared_value;
}

void push_history(Record& r, const HistoryPush& p) {
  auto& h = r.history;
  for (std::size_t k = kHistoryLength - 1; k >= 1; --k) h[k] = h[k - 1];
  h[0].time = p.time_word;
  h[0].car = p.car;
  h[0].course_and_direction = static_cast<std::uint8_t>(course_kind(p.course, p.direction));
  h[0].result = p.result;
  h[0].round_or_best_lap = p.detail;
  h[0].kind_and_code = static_cast<std::uint8_t>(p.mode_kind + p.mode_code * 16);
  if (r.race_count != 9999) ++r.race_count;
}

}  // namespace kamata::career
