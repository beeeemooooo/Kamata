// The Time Attack's tables of the five best over made-up records: the place (strictly faster than the entry), the insert with the game's string copy, and the bytes the first place's shift reads from in front of the table.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "career/rules/game_string.h"
#include "career/rules/time_attack_rank.h"
#include "check.h"

int g_failures = 0;

namespace {

namespace career = kamata::career;
using career::Record;
using career::TimeAttackTable;

void setEntry(career::NamedValue& entry, std::uint32_t value, const char* name) {
  entry.value = value;
  entry.name.fill(0);
  std::memcpy(entry.name.data(), name, std::strlen(name));
}

std::string nameOf(const career::NamedValue& entry) { return std::string(reinterpret_cast<const char*>(entry.name.data())); }

void setTyped(Record& record, const char* name) {
  record.name_short.fill(0);
  std::memcpy(record.name_short.data(), name, std::strlen(name));
}

}  // namespace

int main() {
  // The place: the first entry the time is strictly faster than; a tie or a slower time takes none of the entries it does not beat.
  {
    Record r{};
    for (std::size_t i = 0; i < career::kTimeRanks; ++i) setEntry(r.time_attack[1].best_lap[3][i], static_cast<std::uint32_t>(1000 + i * 100), "X");
    CHECK(career::timeAttackPlaceOf(r, 1, 3, TimeAttackTable::BestLap, 999) == 0);
    CHECK(career::timeAttackPlaceOf(r, 1, 3, TimeAttackTable::BestLap, 1000) == 1);
    CHECK(career::timeAttackPlaceOf(r, 1, 3, TimeAttackTable::BestLap, 1350) == 4);
    CHECK(career::timeAttackPlaceOf(r, 1, 3, TimeAttackTable::BestLap, 1400) == career::kNoTimeAttackPlace);
    CHECK(career::timeAttackPlaceOf(r, 1, 3, TimeAttackTable::BestTotal, 5) == career::kNoTimeAttackPlace);   // the other table is empty (all zero)
  }

  // A run into the middle moves the places below it down; the last one falls out.
  {
    Record r{};
    for (std::size_t i = 0; i < career::kTimeRanks; ++i) setEntry(r.time_attack[0].best_total[5][i], static_cast<std::uint32_t>(100 * (i + 1)), (std::string("N") + std::to_string(i)).c_str());
    setTyped(r, "NEW");
    career::insertTimeAttackRun(r, 0, 5, TimeAttackTable::BestTotal, 2, 250);
    const auto& t = r.time_attack[0].best_total[5];
    CHECK(t[0].value == 100 && nameOf(t[0]) == "N0");
    CHECK(t[1].value == 200 && nameOf(t[1]) == "N1");
    CHECK(t[2].value == 250 && nameOf(t[2]) == "NEW");
    CHECK(t[3].value == 300 && nameOf(t[3]) == "N2");
    CHECK(t[4].value == 400 && nameOf(t[4]) == "N3");
  }

  // The string copy leaves the old tail of a longer name.
  {
    Record r{};
    setEntry(r.time_attack[0].best_lap[0][0], 500, "LONGNAME");
    setTyped(r, "AB");
    career::insertTimeAttackRun(r, 0, 0, TimeAttackTable::BestLap, 0, 100);
    CHECK(nameOf(r.time_attack[0].best_lap[0][1]) == "LONGNAME");
    CHECK(r.time_attack[0].best_lap[0][0].name[0] == 'A' && r.time_attack[0].best_lap[0][0].name[1] == 'B' && r.time_attack[0].best_lap[0][0].name[2] == 0);
  }

  // The 12 bytes in front of a table: the previous course kind's last name; for the first kind of the lap table the tag and what precedes the class block; for the first total table the last lap entry's name.
  {
    Record r{};
    setEntry(r.time_attack[2].best_lap[4][4], 1, "PREVKIND");
    CHECK(career::bytesBeforeTimeAttackTable(r, 2, 5, TimeAttackTable::BestLap)[0] == 'P');
    setEntry(r.time_attack[2].best_lap[13][4], 1, "LASTLAP");
    CHECK(career::bytesBeforeTimeAttackTable(r, 2, 0, TimeAttackTable::BestTotal)[0] == 'L');
    r.time_attack[1].lap_sectors[13][1] = 0x44434241u;   // "ABCD"
    r.time_attack[1].lap_sectors[13][2] = 0x48474645u;   // "EFGH"
    r.time_attack[2].class_tag = {'T', 'A', '3', 0};
    const career::NameBytes before = career::bytesBeforeTimeAttackTable(r, 2, 0, TimeAttackTable::BestLap);
    CHECK(before[0] == 'A' && before[3] == 'D' && before[4] == 'E' && before[7] == 'H' && before[8] == 'T' && before[10] == '3' && before[11] == 0);
    r.gp_course_best[13].best_lap = 0x34333231u;   // "1234"
    const career::NameBytes first = career::bytesBeforeTimeAttackTable(r, 0, 0, TimeAttackTable::BestLap);
    CHECK(first[0] == '1' && first[3] == '4');
  }

  // A table the record does not have, and a place outside the five: no place, no write.
  {
    Record r{};
    const Record before = r;
    CHECK(career::timeAttackPlaceOf(r, -1, 0, TimeAttackTable::BestLap, 1) == career::kNoTimeAttackPlace);
    CHECK(career::timeAttackPlaceOf(r, static_cast<int>(career::kClassCount), 0, TimeAttackTable::BestLap, 1) == career::kNoTimeAttackPlace);
    CHECK(career::timeAttackPlaceOf(r, 0, static_cast<int>(career::kCourseKinds), TimeAttackTable::BestTotal, 1) == career::kNoTimeAttackPlace);
    career::insertTimeAttackRun(r, 0, 0, TimeAttackTable::BestLap, career::kNoTimeAttackPlace, 5);
    career::insertTimeAttackRun(r, 0, 0, TimeAttackTable::BestLap, career::kTimeAttackPlaces, 5);
    career::insertTimeAttackRun(r, 0, 99, TimeAttackTable::BestLap, 0, 5);
    CHECK(std::memcmp(&r, &before, sizeof r) == 0);
  }

  // The game's string copy (strcpy: the old tail stays after the new terminator).
  {
    career::NameBytes dst{}, src{};
    std::memcpy(dst.data(), "ABCDEFG", 8);
    std::memcpy(src.data(), "xy", 3);
    career::copy_game_string(dst, src);
    CHECK(dst[0] == 'x' && dst[1] == 'y' && dst[2] == 0 && dst[3] == 'D' && dst[6] == 'G');
  }

  if (g_failures == 0) std::printf("time attack rank: ok\n");
  return g_failures == 0 ? 0 : 1;
}
