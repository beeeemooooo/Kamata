#include "load/course_load.h"

#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include <tuple>
#include <utility>

#include "sim/look_ahead.h"

namespace kamata::load {
namespace {

// The loops below copy the pack's arrays into the simulation's: the sizes are the same by construction, and a change on either side fails here, not in a loop.
static_assert(sim::kLanePoints == assets::kCourseLanePoints, "a node has the same lane points in the pack and in the simulation");
static_assert(sim::kMaxRaceCars <= assets::kCourseStartSlots, "the pack's start line holds a slot for every car of the pool");
static_assert(std::tuple_size_v<decltype(sim::LanePointData::offset)> == std::tuple_size_v<decltype(assets::CourseLanePoint::offset)>, "three offsets a lane point");
static_assert(std::tuple_size_v<decltype(sim::CourseLane::shift)> == std::tuple_size_v<decltype(assets::CourseLane::shift)>, "three shifts a lane");

// Group 2's shift (installer 0x20A1C8): the nodes it lowers and the two floats of the executable's data it lowers them by (the first for the first and third node).
constexpr std::uint32_t kGroupWithShift = 2;
constexpr std::size_t kShiftedFirstNode = 149, kShiftedSecondNode = 150, kShiftedThirdNode = 151;
constexpr std::uint32_t kShiftFirstAddress = 0x332B14, kShiftSecondAddress = 0x332B18;

sim::CourseNode nodeOf(const assets::CourseNode& in) {
  sim::CourseNode out{};
  out.point = {in.point[0], in.point[1], in.point[2], in.point[3]};
  for (std::size_t k = 0; k < in.lanePoints.size(); ++k) {
    for (std::size_t i = 0; i < in.lanePoints[k].offset.size(); ++i) out.lanePoints[k].offset[i] = in.lanePoints[k].offset[i];
    out.lanePoints[k].flags = static_cast<std::int16_t>(in.lanePoints[k].flags);  // the game reads the halfword signed
  }
  return out;
}

sim::CourseSegment segmentOf(const assets::CourseSegment& s) {
  return {s.lengthWord, s.roadAngle, s.leftWidth, s.rightWidth, s.leftRoom, s.rightRoom, s.angle, s.length, s.taper};
}

sim::CourseLane laneOf(const assets::CourseLane& l) { return {{l.shift[0], l.shift[1], l.shift[2]}, l.angle, l.base, l.factor, l.center, l.left, l.right}; }

sim::StartGrid startGridOf(const assets::CourseStartGrid& in) {
  sim::StartGrid grid{};
  grid.firstWord = in.words[0];
  grid.gates = {in.words[1], in.words[2]};
  grid.secondWord = in.words[3];
  for (std::size_t i = 0; i < grid.gaps.size(); ++i) grid.gaps[i] = in.gaps[i];
  for (std::size_t i = 0; i < grid.slots.size(); ++i) grid.slots[i] = {in.slots[i].x, in.slots[i].z, in.slots[i].heading};
  return grid;
}

// Every refusal names the group the way the pack's parser does.
core::Outcome<LoadedCourse> refused(std::uint32_t group, const std::string& why) {
  return core::Outcome<LoadedCourse>::failure("course group " + std::to_string(group) + ": " + why);
}

bool positiveNumber(float value) { return value > 0.0f && std::isfinite(value); }

// What the stages that walk the course take as given (docs/ARCHITECTURE.md D26; they do not end otherwise): a table for every node, more nodes than the look-ahead reaches
// back, a positive length word, segment length and lane base step for each node, a ring that fits its word, and a start line that starts at a node. Not checked: the taper and
// factor terms that join the length and the base in a step (the disc's are small), and the sums that place the cars from the start line.
core::Status checkWalkable(const assets::CoursePack& pack, std::size_t direction) {
  const std::size_t count = pack.nodes.size();
  if (pack.segments.size() != count || pack.lanes[direction].size() != count || pack.flags.size() != count) {
    return core::failed("the tables do not have a record for each of the " + std::to_string(count) + " nodes");
  }
  if (count < static_cast<std::size_t>(sim::kLookAheadMinNodes)) {
    return core::failed(std::to_string(count) + " nodes, fewer than the " + std::to_string(sim::kLookAheadMinNodes) + " the look-ahead needs");
  }
  std::int64_t ring = 0;
  for (std::size_t i = 0; i < count; ++i) {
    const assets::CourseSegment& segment = pack.segments[i];
    if (segment.lengthWord <= 0) return core::failed("the length word of node " + std::to_string(i) + " is " + std::to_string(segment.lengthWord) + ", not positive");
    if (!positiveNumber(segment.length)) return core::failed("the length of node " + std::to_string(i) + "'s segment is not a positive number");
    if (!positiveNumber(pack.lanes[direction][i].base)) return core::failed("the base step of node " + std::to_string(i) + "'s lane is not a positive number");
    ring += segment.lengthWord;
  }
  if (ring > std::numeric_limits<std::int32_t>::max()) return core::failed("the ring is longer than its 32-bit word");
  const std::int32_t start = pack.startGrids[direction].words[0];
  if (start < 0 || static_cast<std::size_t>(start) >= count) return core::failed("the start line's first node is " + std::to_string(start) + ", not a node of the course");
  return core::done();
}

}  // namespace

core::Outcome<LoadedCourse> loadCourse(const assets::CoursePack& pack, const CourseChoice& choice, const assets::ExecutableImage& image) {
  if (choice.group >= assets::kCourseGroups) return refused(choice.group, "the disc has " + std::to_string(assets::kCourseGroups));
  if (pack.flagsCourseWord != choice.group) return refused(choice.group, "the pack is the one of group " + std::to_string(pack.flagsCourseWord));
  const std::size_t direction = choice.reverse ? 1 : 0;
  if (const core::Status status = checkWalkable(pack, direction); !status.ok()) return refused(choice.group, status.error);

  LoadedCourse loaded;
  sim::Course& course = loaded.course;
  for (const assets::CourseNode& node : pack.nodes) course.nodes.push_back(nodeOf(node));

  if (choice.group == kGroupWithShift) {
    if (course.nodes.size() <= kShiftedThirdNode) {
      return refused(choice.group, std::to_string(course.nodes.size()) + " nodes, too few for the shift of node " + std::to_string(kShiftedThirdNode));
    }
    assets::ImageReader reader(image);
    const float first = reader.f32(kShiftFirstAddress), second = reader.f32(kShiftSecondAddress);
    if (const core::Status status = reader.status(); !status.ok()) return refused(choice.group, status.error);
    course.nodes[kShiftedFirstNode].point.y -= first;
    course.nodes[kShiftedSecondNode].point.y -= second;
    course.nodes[kShiftedThirdNode].point.y -= first;
  }

  // The ring is the sum of the length words (checked to be positive and to fit).
  for (const assets::CourseSegment& segment : pack.segments) {
    course.segments.push_back(segmentOf(segment));
    course.ring += segment.lengthWord;
  }
  for (const assets::CourseLane& lane : pack.lanes[direction]) course.lanes.push_back(laneOf(lane));
  course.flags = pack.flags;
  loaded.startGrid = startGridOf(pack.startGrids[direction]);
  return core::Outcome<LoadedCourse>::success(std::move(loaded));
}

}  // namespace kamata::load
