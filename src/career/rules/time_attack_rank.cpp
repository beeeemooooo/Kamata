#include "career/rules/time_attack_rank.h"

#include <cstddef>

#include "career/rules/game_string.h"

namespace kamata::career {

namespace {

using Entries = std::array<NamedValue, kTimeRanks>;

Entries& entriesOf(Record& record, int time_attack_class, int course_kind, TimeAttackTable table) {
  TimeAttackClass& block = record.time_attack[static_cast<std::size_t>(time_attack_class)];
  return table == TimeAttackTable::BestLap ? block.best_lap[static_cast<std::size_t>(course_kind)] : block.best_total[static_cast<std::size_t>(course_kind)];
}

const Entries& entriesOf(const Record& record, int time_attack_class, int course_kind, TimeAttackTable table) {
  const TimeAttackClass& block = record.time_attack[static_cast<std::size_t>(time_attack_class)];
  return table == TimeAttackTable::BestLap ? block.best_lap[static_cast<std::size_t>(course_kind)] : block.best_total[static_cast<std::size_t>(course_kind)];
}

bool validTable(int time_attack_class, int course_kind) {
  return 0 <= time_attack_class && static_cast<std::size_t>(time_attack_class) < kClassCount && 0 <= course_kind && static_cast<std::size_t>(course_kind) < kCourseKinds;
}

void putWord(NameBytes& bytes, std::size_t at, std::uint32_t word) {
  for (std::size_t b = 0; b < 4; ++b) bytes[at + b] = static_cast<std::uint8_t>(word >> (8 * b));
}

}  // namespace

int timeAttackPlaceOf(const Record& record, int time_attack_class, int course_kind, TimeAttackTable table, std::int32_t time) {
  if (!validTable(time_attack_class, course_kind)) return kNoTimeAttackPlace;
  const Entries& entries = entriesOf(record, time_attack_class, course_kind, table);
  for (int i = 0; i < kTimeAttackPlaces; ++i)
    if (time < static_cast<std::int32_t>(entries[static_cast<std::size_t>(i)].value)) return i;
  return kNoTimeAttackPlace;
}

NameBytes bytesBeforeTimeAttackTable(const Record& record, int time_attack_class, int course_kind, TimeAttackTable table) {
  const std::size_t last = kCourseKinds - 1;
  const std::size_t kind = static_cast<std::size_t>(course_kind);
  const TimeAttackClass& block = record.time_attack[static_cast<std::size_t>(time_attack_class)];
  if (table == TimeAttackTable::BestTotal) return kind > 0 ? block.best_total[kind - 1][kTimeRanks - 1].name : block.best_lap[last][kTimeRanks - 1].name;
  if (kind > 0) return block.best_lap[kind - 1][kTimeRanks - 1].name;
  // The first table of a class: eight bytes of what precedes the class block, then the block's tag. In front of the first class are the Grand Prix's per-course bests, in front of the others the previous class's
  // last sector times.
  NameBytes bytes{};
  if (time_attack_class == 0) {
    putWord(bytes, 0, record.gp_course_best[last].best_lap);
    putWord(bytes, 4, record.gp_course_best[last].best_total);
  } else {
    const auto& sectors = record.time_attack[static_cast<std::size_t>(time_attack_class - 1)].lap_sectors[last];
    putWord(bytes, 0, sectors[1]);
    putWord(bytes, 4, sectors[2]);
  }
  for (std::size_t i = 0; i < block.class_tag.size(); ++i) bytes[8 + i] = block.class_tag[i];
  return bytes;
}

void insertTimeAttackRun(Record& record, int time_attack_class, int course_kind, TimeAttackTable table, int place, std::int32_t time) {
  if (!validTable(time_attack_class, course_kind) || place < 0 || place >= kTimeAttackPlaces) return;   // a place `timeAttackPlaceOf` never gives: nothing is written
  const NameBytes before = bytesBeforeTimeAttackTable(record, time_attack_class, course_kind, table);
  Entries& entries = entriesOf(record, time_attack_class, course_kind, table);
  for (int j = kTimeAttackPlaces - 1; j >= place; --j) {
    const std::size_t to = static_cast<std::size_t>(j);
    if (j > 0) {
      entries[to].value = entries[to - 1].value;
      copy_game_string(entries[to].name, entries[to - 1].name);
    } else {
      copy_game_string(entries[to].name, before);
    }
  }
  const std::size_t at = static_cast<std::size_t>(place);
  entries[at].value = static_cast<std::uint32_t>(time);
  copy_game_string(entries[at].name, record.name_short);
}

}  // namespace kamata::career
