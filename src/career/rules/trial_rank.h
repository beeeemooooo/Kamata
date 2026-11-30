#pragma once
// The 99 trial's table of the five best runs (rule of the results handler 0x271BE8; K8 U6): which place a run takes, how it is written in, and how the typed name is trimmed. The table is the record's
// `trial_rank` (laps and a 12-byte name) and `trial_rank_ext` (time and distance). Quirks of the game are kept: the shift also moves entry `place - 1` into `place` (overwritten after), and the names move by the string
// copy that stops at the terminator, so a shorter name over a longer one keeps the old tail.
#include <cstdint>

#include "career/record.h"

namespace kamata::career {

inline constexpr int kTrialPlaces = 5;
inline constexpr int kNoTrialPlace = -1;
inline constexpr std::int32_t kDistanceUnit = 0xBE8;   // the table keeps the distance in whole units of this size, times a hundred

// The place of a run: the first entry with fewer laps, or the same laps and a slower time; `kNoTrialPlace` when no entry is beaten.
int trialPlaceOf(const Record& record, std::int32_t laps, std::int32_t time);

// What lies in the record directly before the table (the last three words of the unread sector table, little-endian): the source the game's shift reads for the first place.
NameBytes bytesBeforeTrialRank(const Record& record);

// Writes a run into `place`: the places below move down, then the run's laps, time, distance and the typed name (`name_short`) fill it.
void insertTrialRun(Record& record, int place, std::int32_t laps, std::int32_t time, std::int32_t distance);

// The typed name is trimmed when it fills all eight characters and ends in a space: the trailing spaces become terminators (the first character stays).
void trimTypedName(Record& record);

}  // namespace kamata::career
