// The course look-up under a position and the flagged-node search (docs/behaviour/simstate.md 8.9).
#include <cstddef>
#include <optional>

#include "sim/bound_support.h"
#include "sim/bound_tree.h"
#include "sim/course_segment_search.h"
#include "sim/lookup_stage.h"
#include "sim/road_record.h"
#include "sim/search_record.h"
#include "sim/road_under_stage.h"
#include "sim/segment_stage.h"

namespace kamata::sim {

using bound::fail;

std::int32_t BoundTree::flaggedNode(std::int32_t first, std::int32_t second, std::uint32_t bit) const {
  const std::int32_t count = course_.count();
  if (count < 1 || first < 0 || first >= count || second < 0 || second >= count) fail("flaggedNode", "a flagged node is searched outside the course");
  return firstFlaggedNode(first, second, count, bit, [this](std::int32_t node) { return course_.flagWord(node); });
}

std::optional<std::int32_t> BoundTree::segmentSearch(SearchRecord& search) {
  const std::int32_t count = course_.count();
  if (count <= 0) fail("segmentSearch", "the course has no nodes");
  return searchCourseSegment(search, data_.constants.search, course_);   // (the "addresses" of the nodes that the record keeps are the node numbers plus one: nothing in the lookups reads them back)
}

float BoundTree::courseLookUp(RoadRecord& road, SearchRecord& search) {
  const std::int32_t count = course_.count();
  if (count <= 0) fail("courseLookUp", "the course has no nodes");
  const bool reverse = state_.race.reverse != 0;
  const auto nodeRefOf = [](std::int32_t at) { return static_cast<std::uint32_t>(at) + 1; };
  const auto roadNode = [this](std::int32_t at) { return course_.roadNode(at); };
  const auto start = [this](std::int32_t at) { return course_.start(at); };
  const auto record = [this](std::int32_t at) { return course_.segmentRecord(at); };
  const std::optional<float> height = stepCourseLookUp(
      road, search, table(), [&] { return segmentSearch(search); },
      [&] { return stepRoadUnder(road, search, data_.constants.road, count, nodeRefOf, roadNode, [&] { stepSegmentRoom(road.room, reverse, start, record); }); });
  if (!height) fail("courseLookUp", "the point is in no segment");
  return *height;
}

// 0x20AD40: the point, the segment to start from and the direction straight up go into the records and the look-up runs on them.
float BoundTree::lookUpHeight(const core::Vec4& position, std::int32_t node) {
  RoadRecord road{};
  SearchRecord search{};
  return stepLookUpAt(road, search, position, node, [&] { return courseLookUp(road, search); });
}

}  // namespace kamata::sim
