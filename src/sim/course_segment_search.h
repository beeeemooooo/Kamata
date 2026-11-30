#pragma once
// 0x20E8F0 over a course: the segment search (`stepSegmentSearch`) with the course's nodes, and the node numbers plus one as the "addresses" the record keeps (nothing reads them back). The one place that wires the
// stage to `CourseView`: `BoundTree::segmentSearch` (the update tree's calls) and the race camera's chase ground test (camera_modes.cpp) both use it.
#include <cstdint>
#include <optional>

#include "sim/course_data.h"
#include "sim/search_record.h"
#include "sim/segment_search.h"
#include "sim/segment_stage.h"

namespace kamata::sim {

inline std::optional<std::int32_t> searchCourseSegment(SearchRecord& search, const SearchConstants& constants, const CourseView& course) {
  return stepSegmentSearch(search, constants, course.count(), [&course](std::int32_t at) { return course.searchNode(at); }, [](std::int32_t at) { return static_cast<std::uint32_t>(at) + 1; });
}

}  // namespace kamata::sim
