#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// course-survey <disc> [--expect key=value]...: parses the seven course packs of a disc (a CHD or a folder), compares the entries that copy
// their sections and counts the relations of docs/formats/COURSE.md over every node. Each --expect names a figure (packs, parsed, tables,
// flags, nodes, lengths, lengthwords, roadangles, totals, startnodes, zones, digest) and fails the run when it differs. Exit 0 all well,
// 1 a problem or an unmet expectation, 2 usage or a disc that cannot be opened.
int runCourseSurvey(std::span<const std::string_view> args);

}  // namespace kamata::tool
