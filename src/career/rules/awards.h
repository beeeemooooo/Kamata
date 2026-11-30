#pragma once
// The award list (rule RL02 of docs/status/k8/ledger-rules.md; the game's `0x251240` and `0x251620`): the 30-slot list in the record's `event_log` of what the
// player is to be told after a race (an unlock, a new best, the points left), with its count. An award is a kind, two arguments and a value; entry 0 is never
// used, the first free entry is `event_log_count + 1`. Only some kinds merge (9 to 14, 16, 21 to 27, 46 and 47: the second award replaces, raises or adds to
// the entry of the first, or is refused; kinds 13 and 14 keep the lower value of the same news); every other kind always appends, a duplicate too. A list that holds 28 awards keeps taking new ones in its last entry (the count stays 28; the game's shifting of the oldest entries out is for a
// count of 29 or more, which the count's range never reaches). Pure functions of the record: no other state is read or written.
#include <cstdint>

#include "career/record.h"

namespace kamata::career {

// Kinds the rules themselves raise (others are the screens').
inline constexpr std::int32_t kAwardPointsLeft = 0x2E;   // the points to unlock after a race, carried as `a`
inline constexpr std::int32_t kAwardPointsSpent = 0x2F;  // the points ran out
inline constexpr std::int32_t kAwardDistance250k = 0x34;
inline constexpr std::int32_t kAwardDistance500k = 0x37;
inline constexpr std::int32_t kAwardDistance1500k = 0x38;

// Raises one award. `a` and `b` and `value` are compared whole (an argument above 255 never matches a stored byte) and stored as their low byte. The count
// is expected in 0..28 (the stored range). A larger count (not reachable by the game's own writes, but an imported file can hold one) is outside the rules: the
// game would write the award past the list; here the entries from 2 on move up one place, entry 29 takes the award and the count becomes 28.
void raise_award(Record& record, std::int32_t kind, std::int32_t a, std::int32_t b, std::int32_t value);

// Empties the list: every entry zero and the count zero.
void clear_awards(Record& record);

}  // namespace kamata::career
