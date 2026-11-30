#pragma once
// The course tables of `SimData` made from the disc's pack, the way the game's installers make them (docs/formats/COURSE.md 9; docs/behaviour/setup-and-seed.md 3.1 and 6.3):
// `sim::Course` (nodes with their lane points, segments, the lane table of the played direction, the node flags and the ring) and `sim::StartGrid` (the start line of the
// played direction). The pack's records (assets/course_pack.h) are the disc's bytes; what a race adds is decided here and nowhere else:
//
//  - the direction (hub +0x10) picks the start line, the lane table of the pack (the zone and class-row halves are not read by the simulation yet: not here);
//  - for course group 2 the loader lowers the height of nodes 149 and 151 by the float at 0x332B14 and of node 150 by the one at 0x332B18 (executable data, 0.05 and 0.06);
//  - the ring is the sum of the segments' length words (not on the disc).
//
// What is left out, because nothing the simulation reads is there: the start line's slots 14 to 17 (the pool has 14 cars), its words +4 and +8, its side bounds and
// the slots' heights; the segment's last word; the lane record's halfword at +6. A lane point's flags and the lane shifts widen to 32 bits with their sign.
//
// The loader reads no file: the host hands it the parsed pack and the executable's image.
#include <cstdint>

#include "assets/course_pack.h"
#include "assets/executable_image.h"
#include "core/outcome.h"
#include "sim/course_data.h"
#include "sim/start_grid_record.h"

namespace kamata::load {

// The two hub words the course's installers read (docs/formats/COURSE.md 1).
struct CourseChoice {
  std::uint32_t group = 0;       // hub +0x18: the course (0 to 6), whose pack is R5.ALL entry 253 + group
  bool reverse = false;   // hub +0x10: the course run the other way
};

struct LoadedCourse {
  sim::Course course;
  sim::StartGrid startGrid;
};

// What the stages that walk the course need (D26: they do not end otherwise) is checked here, once, with a message that names the node: a table for every node, at
// least `sim::kLookAheadMinNodes` of them, a positive length word, segment length and lane base step for each, a ring that fits its word, and a start line that
// starts at a node of the course (the taper and factor terms that join a step's length and base are assumed small, as on the disc; the sums that place the cars from the start line
// are not checked). The ring is longer than 2^31 only in a damaged pack, so no wrap is reproduced.
//
// Fails, saying why, for those, for a group that is not one of the disc's seven, for a pack that is not the pack of that group (its section 7 names another), for group 2
// with too few nodes for its shift, and for a shift float the executable's file does not hold (the failure names the address).
core::Outcome<LoadedCourse> loadCourse(const assets::CoursePack& pack, const CourseChoice& choice, const assets::ExecutableImage& image);

}  // namespace kamata::load
