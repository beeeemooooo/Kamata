#pragma once
// The survey of the course packs (docs/formats/COURSE.md, 8): each of the seven packs of the disc parsed, the copies in other entries
// compared with their sections, and the relations the format page states counted over every node. The counts are what the gate of K2
// asserts ("N of N").
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "assets/course_pack.h"
#include "assets/release.h"
#include "assets/r5_archive.h"

namespace kamata::assets {

struct CourseSurvey {
  std::uint32_t packs = 0;         // courses expected: kCourseGroups
  std::uint32_t parsed = 0;        // packs that parse (every section the size and the offsets its header and node count give)
  std::uint32_t tablesCopies = 0;  // entries `courseTablesFirst` + g equal to section 0 (the entry stops where the section's padding starts)
  std::uint32_t flagsCopies = 0;   // entries `courseFlagsFirst` + g equal to section 7
  std::uint64_t nodes = 0;         // the nodes of all packs
  std::uint64_t segmentLengths = 0;     // nodes whose segment's length is the distance in x and z to the next node (the last to the first), within 1e-3
  std::uint64_t segmentLengthWords = 0; // nodes whose length word is 100 * length truncated
  std::uint64_t segmentRoadAngles = 0;  // nodes whose road angle is atan2(dz, dx) to the next node, within 2e-3
  std::uint32_t lengthTotals = 0;       // packs whose header length is the sum of the segments' lengths, within 1e-4 of it
  std::uint32_t startNodes = 0;         // start lines (a pack has two) whose start node is a node of the course
  std::uint32_t startNodesExpected = 0;
  std::uint32_t zoneRanges = 0;         // zone ranges (four a direction, two directions, seven packs) whose nodes are zero or nodes of the course
  std::uint32_t zoneRangesExpected = 0;
  std::uint64_t digest = 0;             // FNV-1a over the seven packs' own hashes and sizes, in group order
  std::vector<std::string> problems;    // one per entry or pack that failed, in group order
};

// Adds one parsed pack's figures: its nodes and the relations counted over them, the header length, the start lines and the zone ranges.
void addCourseFigures(const CoursePack& course, CourseSurvey& survey);

// Whether `copy` is the first bytes of `section` and the rest of the section is zero padding of less than 16 bytes (what the entries `courseTablesFirst` + g and
// `courseFlagsFirst` + g are to sections 0 and 7).
bool isCourseCopy(std::span<const std::uint8_t> copy, std::span<const std::uint8_t> section);

// Reads the packs and their copies from `archive`. A pack or a copy that cannot be read or does not agree is a problem in the result and a figure
// that falls short of its total.
CourseSurvey surveyCourses(R5Archive& archive, const EntryNumbers& entries);

}  // namespace kamata::assets
