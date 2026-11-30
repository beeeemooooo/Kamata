#include "assets/course_survey.h"

#include <cmath>
#include <string>

#include "core/atan.h"
#include "core/hash.h"

namespace kamata::assets {
namespace {

constexpr double kLengthTolerance = 1e-3, kAngleTolerance = 2e-3, kTotalTolerance = 1e-4;
constexpr double kPi = 3.14159265358979323846;
constexpr std::size_t kMaxCopyPadding = 16;
// The entries that copy a section of the pack are the release's (EntryNumbers): the first section and the seventh (docs/formats/COURSE.md 1).
constexpr std::size_t kTablesSection = 0, kFlagsSection = 7;

double distance2D(const CourseNode& a, const CourseNode& b) {
  const double dx = double{b.point[0]} - double{a.point[0]}, dz = double{b.point[2]} - double{a.point[2]};
  return std::sqrt(dx * dx + dz * dz);
}

double angleDifference(double a, double b) {
  double d = a - b;
  if (d > kPi) d -= 2 * kPi;
  if (d < -kPi) d += 2 * kPi;
  return std::fabs(d);
}

void countNodes(const CoursePack& course, CourseSurvey& survey) {
  const std::size_t count = course.nodeCount();
  double total = 0;
  survey.nodes += count;
  for (std::size_t i = 0; i < count; ++i) {
    const CourseNode& node = course.nodes[i];
    const CourseNode& next = course.nodes[(i + 1) % count];
    const CourseSegment& segment = course.segments[i];
    total += double{segment.length};
    if (std::fabs(distance2D(node, next) - double{segment.length}) <= kLengthTolerance) ++survey.segmentLengths;
    // The product is taken in double and truncated: the lengths are positive, so this is the floor.
    if (segment.lengthWord == static_cast<std::int32_t>(100.0 * double{segment.length})) ++survey.segmentLengthWords;
    const double heading = core::arctangent2Core(next.point[2] - node.point[2], next.point[0] - node.point[0]);
    if (angleDifference(heading, double{segment.roadAngle}) < kAngleTolerance) ++survey.segmentRoadAngles;
  }
  if (std::fabs(total - double{course.totalLength}) <= kTotalTolerance * total) ++survey.lengthTotals;
}

void countRanges(const CoursePack& course, CourseSurvey& survey) {
  const std::uint32_t count = static_cast<std::uint32_t>(course.nodeCount());
  for (const CourseStartGrid& grid : course.startGrids) {
    ++survey.startNodesExpected;
    if (grid.words[0] >= 0 && static_cast<std::uint32_t>(grid.words[0]) < count) ++survey.startNodes;
  }
  for (const auto& direction : course.zones) {
    for (const CourseZone& zone : direction) {
      ++survey.zoneRangesExpected;
      if (zone.first < count && zone.second < count) ++survey.zoneRanges;
    }
  }
}

// Reads the entry `index` and counts it when it is a copy of `section`; says why not otherwise.
void checkCopy(R5Archive& archive, std::size_t index, std::span<const std::uint8_t> section, std::uint32_t& copies, const std::string& name,
               CourseSurvey& survey) {
  const auto entry = archive.readUnpacked(index);
  if (!entry.ok()) {
    survey.problems.push_back(name + entry.error);
  } else if (isCourseCopy(entry.value, section)) {
    ++copies;
  } else {
    survey.problems.push_back(name + "entry " + std::to_string(index) + " is not a copy of its section of the pack");
  }
}

void hashInto(std::uint64_t& digest, const std::vector<std::uint8_t>& pack) {
  const std::uint64_t hash = core::fnv1a64(pack.data(), pack.size());
  const std::uint64_t size = pack.size();
  digest = core::fnv1a64(&hash, sizeof hash, digest);
  digest = core::fnv1a64(&size, sizeof size, digest);
}

}  // namespace

bool isCourseCopy(std::span<const std::uint8_t> copy, std::span<const std::uint8_t> section) {
  if (copy.size() > section.size() || section.size() - copy.size() >= kMaxCopyPadding) return false;
  for (std::size_t i = 0; i < copy.size(); ++i) {
    if (copy[i] != section[i]) return false;
  }
  for (std::size_t i = copy.size(); i < section.size(); ++i) {
    if (section[i] != 0) return false;
  }
  return true;
}

void addCourseFigures(const CoursePack& course, CourseSurvey& survey) {
  countNodes(course, survey);
  countRanges(course, survey);
}

CourseSurvey surveyCourses(R5Archive& archive, const EntryNumbers& entries) {
  CourseSurvey survey;
  survey.packs = kCourseGroups;
  survey.digest = core::kFnvOffset;
  for (std::uint32_t group = 0; group < kCourseGroups; ++group) {
    const std::string name = "course " + std::to_string(group) + ": ";
    const auto pack = archive.readUnpacked(entries.coursePackFirst + group);
    if (!pack.ok()) {
      survey.problems.push_back(name + pack.error);
      continue;
    }
    hashInto(survey.digest, pack.value);
    const auto sections = splitCoursePack(pack.value);
    if (!sections.ok()) {
      survey.problems.push_back(name + sections.error);
      continue;
    }
    const auto parsed = parseCoursePack(sections.value, group);
    if (!parsed.ok()) {
      survey.problems.push_back(parsed.error);
      continue;
    }
    ++survey.parsed;
    addCourseFigures(parsed.value, survey);
    checkCopy(archive, entries.courseTablesFirst + group, sections.value[kTablesSection], survey.tablesCopies, name, survey);
    checkCopy(archive, entries.courseFlagsFirst + group, sections.value[kFlagsSection], survey.flagsCopies, name, survey);
  }
  return survey;
}

}  // namespace kamata::assets
