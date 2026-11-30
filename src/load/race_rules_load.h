#pragma once
// What the race's rules read (`sim::RulesData`): the zones and time limits of the course pack for the direction and the first player's class, and the finish's
// voice limit from the executable (docs/behaviour/rules.md, docs/formats/COURSE.md 6).
#include "assets/course_pack.h"
#include "assets/executable_image.h"
#include "core/outcome.h"
#include "load/race_selection.h"
#include "sim/rules_data.h"

namespace kamata::load {

// The zones are the direction's half of section 3; the limits are the row section 4 holds for the first player's class and choice (`class * 3 + choice` below
// class 6, `class + 0x12` above; the hub's words, which a race with no player leaves as they were). Fails when the class names a row the section does not have.
core::Outcome<sim::RulesData> loadRulesData(const assets::CoursePack& pack, const RaceSelection& selection, const assets::ExecutableImage& image);

}  // namespace kamata::load
