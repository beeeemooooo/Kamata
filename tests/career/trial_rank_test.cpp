// The 99 trial's table of the five best runs over made-up records: which place a run takes, how it is written in (the places below move down, the names by the game's string copy that leaves the old tail), and how the
// typed name is trimmed. The walk W31 proves the same against the oracle for one run; these cases cover the ties, the full shifts and the quirks the walk's single run cannot. The console's divide the results pages share
// (core/convert.h) is checked here too, as it has no test of its own.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "career/rules/trial_rank.h"
#include "career/rules/typed_name.h"
#include "check.h"
#include "core/convert.h"

int g_failures = 0;

namespace {

using kamata::career::Record;
namespace career = kamata::career;

void setEntry(Record& record, int place, std::uint32_t laps, std::uint32_t time, const char* name) {
  const std::size_t at = static_cast<std::size_t>(place);
  record.trial_rank[at].value = laps;
  record.trial_rank_ext[at].time = time;
  std::memset(record.trial_rank[at].name.data(), 0, record.trial_rank[at].name.size());
  std::memcpy(record.trial_rank[at].name.data(), name, std::strlen(name));
}

std::string nameAt(const Record& record, int place) { return std::string(reinterpret_cast<const char*>(record.trial_rank[static_cast<std::size_t>(place)].name.data())); }

void setTyped(Record& record, const char* name) {
  record.name_short.fill(0);
  std::memcpy(record.name_short.data(), name, std::strlen(name));
}

}  // namespace

int main() {
  // The place: more laps first, the same laps by the faster time, none when no entry is beaten.
  {
    Record r{};
    for (int i = 0; i < 5; ++i) setEntry(r, i, static_cast<std::uint32_t>(50 - i * 10), 1000, "X");   // 50, 40, 30, 20, 10 laps
    CHECK(career::trialPlaceOf(r, 60, 5000) == 0);
    CHECK(career::trialPlaceOf(r, 50, 999) == 0);   // the same laps, faster
    CHECK(career::trialPlaceOf(r, 50, 1000) == 1);  // the same laps and time: the next entry (40 laps) is beaten
    CHECK(career::trialPlaceOf(r, 35, 1) == 2);
    CHECK(career::trialPlaceOf(r, 11, 1) == 4);
    CHECK(career::trialPlaceOf(r, 10, 1001) == career::kNoTrialPlace);
    CHECK(career::trialPlaceOf(r, 5, 1) == career::kNoTrialPlace);
  }

  // A run into the middle moves the places below it down and keeps the one that falls off out of the table.
  {
    Record r{};
    for (int i = 0; i < 5; ++i) setEntry(r, i, static_cast<std::uint32_t>(50 - i * 10), static_cast<std::uint32_t>(100 + i), (std::string("N") + std::to_string(i)).c_str());
    setTyped(r, "NEW");
    career::insertTrialRun(r, 2, 35, 777, career::kDistanceUnit * 4);
    CHECK(r.trial_rank[0].value == 50 && nameAt(r, 0) == "N0");
    CHECK(r.trial_rank[1].value == 40 && nameAt(r, 1) == "N1");
    CHECK(r.trial_rank[2].value == 35 && r.trial_rank_ext[2].time == 777 && nameAt(r, 2) == "NEW");
    CHECK(r.trial_rank_ext[2].distance == 400);   // the distance in whole units, times 100
    CHECK(r.trial_rank[3].value == 30 && r.trial_rank_ext[3].time == 102 && nameAt(r, 3) == "N2");
    CHECK(r.trial_rank[4].value == 20 && r.trial_rank_ext[4].time == 103 && nameAt(r, 4) == "N3");
  }

  // The string copy stops at the terminator and leaves what followed: a shorter name over a longer one keeps the old tail.
  {
    Record r{};
    setEntry(r, 0, 9, 1, "LONGNAME");
    setTyped(r, "AB");
    career::insertTrialRun(r, 0, 10, 1, 0);
    CHECK(r.trial_rank[1].value == 9 && nameAt(r, 1) == "LONGNAME");
    CHECK(r.trial_rank[0].name[0] == 'A' && r.trial_rank[0].name[1] == 'B' && r.trial_rank[0].name[2] == 0);
  }

  // The first place's moved-in name is read from before the table (the unread sector table's last words): its characters are the tail the typed name leaves.
  {
    Record r{};
    r.unread_tables.aux_sectors[2][0] = 0x44434241u;   // "ABCD"
    const career::NameBytes before = career::bytesBeforeTrialRank(r);
    CHECK(before[0] == 'A' && before[1] == 'B' && before[2] == 'C' && before[3] == 'D' && before[4] == 0);
    setTyped(r, "X");
    career::insertTrialRun(r, 0, 3, 1, 0);
    CHECK(r.trial_rank[0].name[0] == 'X' && r.trial_rank[0].name[1] == 0 && r.trial_rank[0].name[2] == 'C' && r.trial_rank[0].name[3] == 'D');
  }

  // The typed name's trailing spaces go only when the eighth character is a space: from there down, never the first.
  {
    Record r{};
    setTyped(r, "AB      ");   // eight characters: AB and six spaces
    career::trimTypedName(r);
    CHECK(std::string(reinterpret_cast<const char*>(r.name_short.data())) == "AB");
    setTyped(r, "ABCDEFGH");
    career::trimTypedName(r);
    CHECK(std::string(reinterpret_cast<const char*>(r.name_short.data())) == "ABCDEFGH");
    setTyped(r, "A      Z");   // the eighth is a letter: nothing is trimmed
    career::trimTypedName(r);
    CHECK(std::string(reinterpret_cast<const char*>(r.name_short.data())) == "A      Z");
    setTyped(r, "        ");
    career::trimTypedName(r);
    CHECK(r.name_short[0] == ' ' && r.name_short[1] == 0);   // the first character is never inspected
  }

  // The console's division: a zero divisor gives the largest float of the quotient's sign.
  CHECK(kamata::core::consoleQuotient(1.0f, 0.0f) > 1.0e38f);
  CHECK(kamata::core::consoleQuotient(-1.0f, 0.0f) < -1.0e38f);
  CHECK(kamata::core::consoleQuotient(6.0f, 3.0f) == 2.0f);

  if (g_failures == 0) std::printf("trial rank: ok\n");
  return g_failures == 0 ? 0 : 1;
}
