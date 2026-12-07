#pragma once
// The rule the results' name entry (the 99 trial's state 0xE of `0x271BE8`, the Time Attack's state 0xC of `0x26F6E0`) applies to the name the player typed (D1948 4): the typed name is the record's short name, and
// when it fills all eight characters and ends in a space the trailing spaces become terminators (the first character stays).
#include "career/record.h"

namespace kamata::career {

void trimTypedName(Record& record);

}  // namespace kamata::career
