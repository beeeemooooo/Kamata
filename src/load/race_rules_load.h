#pragma once
// What the race's rules read (`sim::RulesData`): the zones and time limits of the course pack for the direction and the first player's class, and the finish's
// voice limit from the executable (docs/behaviour/rules.md, docs/formats/COURSE.md 6).
#include "assets/course_pack.h"
#include "assets/executable_image.h"
#include "core/outcome.h"
#include "load/race_selection.h"
#include "sim/rules_data.h"

namespace kamata::load {

// The row of the direction's class rows that `0x215E58` points hub +0x394 at for the player's class (hub +0xC0) and choice (+0xC4): `class * 3 + choice` below
// class 6, `class + 0x12` from class 6 up (the choice is not read). The sum is the original's, unchecked: rows 18 to 23 are never named, and a class of 9 or more
// names row 27 or more, which the game reads past the half (`assets::CoursePack::classRowAt`). The HUD kind's reader `0x21AAB8` adds 12 (0xC), not 0x12: the two readers differ in the original.
std::int32_t classRowNumber(std::int32_t carClass, std::int32_t variant);

// The zones are the direction's half of section 3; the limits are the row `classRowNumber` names for the first player's class and choice (the hub's words,
// which a race with no player leaves as they were), read as the original reads it. Fails when that address is outside the pack's section 4 and 5.
core::Outcome<sim::RulesData> loadRulesData(const assets::CoursePack& pack, const RaceSelection& selection, const assets::ExecutableImage& image);

}  // namespace kamata::load
