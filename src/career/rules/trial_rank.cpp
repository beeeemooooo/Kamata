#include "career/rules/trial_rank.h"

#include <array>
#include <cstddef>
#include <tuple>

#include "career/rules/game_string.h"

namespace kamata::career {

namespace {

// In the slot the unread sector table's last entry (0x2124 + 2 * 12) ends exactly where `trial_rank` starts (0x2148: record_layout.h), and an entry is as long as a table name.
static_assert(std::tuple_size_v<decltype(UnreadTables::aux_sectors)::value_type> * sizeof(std::uint32_t) == kNameBytes);
static_assert(std::tuple_size_v<decltype(Record::trial_rank)> == static_cast<std::size_t>(kTrialPlaces));
static_assert(std::tuple_size_v<decltype(Record::trial_rank_ext)> == static_cast<std::size_t>(kTrialPlaces));

}  // namespace

int trialPlaceOf(const Record& record, std::int32_t laps, std::int32_t time) {
  for (int i = 0; i < kTrialPlaces; ++i) {
    const std::int32_t entryLaps = static_cast<std::int32_t>(record.trial_rank[static_cast<std::size_t>(i)].value);
    const std::int32_t entryTime = static_cast<std::int32_t>(record.trial_rank_ext[static_cast<std::size_t>(i)].time);
    if (entryLaps < laps || (entryLaps == laps && time < entryTime)) return i;
  }
  return kNoTrialPlace;
}

NameBytes bytesBeforeTrialRank(const Record& record) {
  NameBytes bytes{};
  const auto& words = record.unread_tables.aux_sectors[2];
  for (std::size_t w = 0; w < words.size(); ++w)
    for (std::size_t b = 0; b < 4; ++b) bytes[w * 4 + b] = static_cast<std::uint8_t>(words[w] >> (8 * b));
  return bytes;
}

void insertTrialRun(Record& record, int place, std::int32_t laps, std::int32_t time, std::int32_t distance) {
  // The game's loop moves entry j from entry j - 1 for j = 4 down to the place itself; for the first place the source is what lies before the table.
  for (int j = kTrialPlaces - 1; j >= place; --j) {
    const std::size_t to = static_cast<std::size_t>(j);
    if (j > 0) {
      const std::size_t from = to - 1;
      record.trial_rank[to].value = record.trial_rank[from].value;
      record.trial_rank_ext[to] = record.trial_rank_ext[from];
      copy_game_string(record.trial_rank[to].name, record.trial_rank[from].name);
    } else {
      copy_game_string(record.trial_rank[to].name, bytesBeforeTrialRank(record));
    }
  }
  const std::size_t at = static_cast<std::size_t>(place);
  record.trial_rank[at].value = static_cast<std::uint32_t>(laps);
  record.trial_rank_ext[at].time = static_cast<std::uint32_t>(time);
  record.trial_rank_ext[at].distance = static_cast<std::uint32_t>(distance / kDistanceUnit * 100);
  copy_game_string(record.trial_rank[at].name, record.name_short);
}

void trimTypedName(Record& record) {
  auto& name = record.name_short;
  if (name[kShortNameMax - 1] != ' ') return;
  name[kShortNameMax - 1] = 0;
  for (std::size_t i = kShortNameMax - 2; i >= 1 && name[i] == ' '; --i) name[i] = 0;
}

}  // namespace kamata::career
