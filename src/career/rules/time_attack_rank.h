#pragma once
// The Time Attack's two tables of the five best (per class and course kind: the best laps, `0x1E2D410`, and the best totals, `0x1E2D870`) and how a run enters them (rule of the results handler `0x26F6E0`; K8 U6).
// A run takes the first place whose entry it beats (strictly faster, the game compares signed words); the places below move down by the game's string copy (`career/rules/game_string.h`: the old name tail stays), the
// time and the typed name (`name_short`) fill the place. Quirk kept: the shift also runs for the place's own entry, which reads the entry before it; for the first place that is the 12 bytes in front of the table.
#include <cstdint>

#include "career/record.h"

namespace kamata::career {

enum class TimeAttackTable { BestLap, BestTotal };

inline constexpr int kTimeAttackPlaces = static_cast<int>(kTimeRanks);
inline constexpr int kNoTimeAttackPlace = -1;

// The place (0 to 4) a time takes in the table of the class and course kind, or `kNoTimeAttackPlace` (also for a class or course kind the record has no table for).
int timeAttackPlaceOf(const Record& record, int time_attack_class, int course_kind, TimeAttackTable table, std::int32_t time);

// What lies in the 12 bytes in front of the table's first entry (the previous course kind's last name, or, for the first course kind, what precedes the table in the record): the first place's shift reads it.
NameBytes bytesBeforeTimeAttackTable(const Record& record, int time_attack_class, int course_kind, TimeAttackTable table);

// Writes a run into `place`: the places from there down move one place, then the time and the typed name fill it. A class, course kind or place outside the tables changes nothing.
void insertTimeAttackRun(Record& record, int time_attack_class, int course_kind, TimeAttackTable table, int place, std::int32_t time);

}  // namespace kamata::career
