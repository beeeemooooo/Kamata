#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// course-card <disc> [--expect key=value]...: reads the course card's 14 scene files (docs/formats/COURSE_CARD.md) and prints, for each, its entry, the camera path's points, the visibility rows and the models'
// parts, strips and vertices, then the totals and a digest of everything read. Exit 0, 1 an expectation differs, 2 usage or file error.
int runCourseCard(std::span<const std::string_view> args);

}  // namespace kamata::tool
