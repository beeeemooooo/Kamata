#include "commands/course_survey_command.h"

#include <cstdio>
#include <string>

#include "assets/course_survey.h"
#include "assets/game_files.h"
#include "command.h"
#include "core/hash.h"
#include "expectations.h"

namespace kamata::tool {
namespace {

// The value of a survey figure as text, or empty for a key the survey does not have.
std::string figure(const assets::CourseSurvey& s, const std::string& key) {
  if (key == "packs") return std::to_string(s.packs);
  if (key == "parsed") return std::to_string(s.parsed);
  if (key == "tables") return std::to_string(s.tablesCopies);
  if (key == "flags") return std::to_string(s.flagsCopies);
  if (key == "nodes") return std::to_string(s.nodes);
  if (key == "lengths") return std::to_string(s.segmentLengths);
  if (key == "lengthwords") return std::to_string(s.segmentLengthWords);
  if (key == "roadangles") return std::to_string(s.segmentRoadAngles);
  if (key == "totals") return std::to_string(s.lengthTotals);
  if (key == "startnodes") return std::to_string(s.startNodes);
  if (key == "zones") return std::to_string(s.zoneRanges);
  if (key == "digest") return core::toHex16(s.digest);
  return {};
}

}  // namespace

int runCourseSurvey(std::span<const std::string_view> args) {
  const char* usage = "usage: kamatatool course-survey <disc: CHD or folder> [--expect key=value]...\n";
  if (args.empty()) {
    std::fprintf(stderr, "%s", usage);
    return kExitError;
  }
  const std::string disc(args[0]);
  Expectations expectations;
  for (std::size_t i = 1; i < args.size(); ++i) {
    const std::string arg(args[i]);
    if (arg == "--expect" && i + 1 < args.size()) {
      if (!expectations.add(args[++i])) return kExitError;
    } else {
      std::fprintf(stderr, "kamatatool: unknown argument '%s'\n%s", arg.c_str(), usage);
      return kExitError;
    }
  }

  auto game = assets::GameFiles::open(disc);
  if (!game.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str());
    return kExitError;
  }
  const assets::CourseSurvey s = assets::surveyCourses(game.value->archive(), game.value->release().entries);
  std::printf("packs         %u\n", s.packs);
  std::printf("parsed        %u of %u\n", s.parsed, s.packs);
  const assets::EntryNumbers& numbers = game.value->release().entries;
  std::printf("tables        %u of %u (entries %u to %u are section 0)\n", s.tablesCopies, s.packs, numbers.courseTablesFirst, numbers.courseTablesFirst + s.packs - 1);
  std::printf("flags         %u of %u (entries %u to %u are section 7)\n", s.flagsCopies, s.packs, numbers.courseFlagsFirst, numbers.courseFlagsFirst + s.packs - 1);
  std::printf("nodes         %llu\n", static_cast<unsigned long long>(s.nodes));
  std::printf("lengths       %llu of %llu\n", static_cast<unsigned long long>(s.segmentLengths), static_cast<unsigned long long>(s.nodes));
  std::printf("lengthwords   %llu of %llu\n", static_cast<unsigned long long>(s.segmentLengthWords), static_cast<unsigned long long>(s.nodes));
  std::printf("roadangles    %llu of %llu\n", static_cast<unsigned long long>(s.segmentRoadAngles), static_cast<unsigned long long>(s.nodes));
  std::printf("totals        %u of %u\n", s.lengthTotals, s.packs);
  std::printf("startnodes    %u of %u\n", s.startNodes, s.startNodesExpected);
  std::printf("zones         %u of %u\n", s.zoneRanges, s.zoneRangesExpected);
  std::printf("digest        %s\n", core::toHex16(s.digest).c_str());
  std::printf("problems      %zu\n", s.problems.size());
  for (const std::string& problem : s.problems) std::printf("  %s\n", problem.c_str());

  return expectations.check([&](const std::string& key) { return figure(s, key); }, s.problems.empty() ? kExitOk : kExitDiffers);
}

}  // namespace kamata::tool
