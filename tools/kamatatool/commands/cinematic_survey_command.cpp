#include "commands/cinematic_survey_command.h"

#include <cstdio>
#include <string>

#include "assets/cinematic_survey.h"
#include "assets/game_files.h"
#include "command.h"
#include "core/hash.h"
#include "survey_options.h"

namespace kamata::tool {
namespace {

std::string count(std::uint64_t value) { return std::to_string(value); }

// The value of a survey figure as text, or empty for a key the survey does not have: the anchors by name, then the counts.
std::string figure(const assets::CinematicSurvey& s, const std::string& key) {
  for (const assets::CinematicAnchor& a : s.anchors) {
    if (key == a.name) return count(a.found);
  }
  if (key == "script_steps") return count(s.scriptSteps);
  if (key == "shots") return count(s.shots);
  if (key == "camera_shots") return count(s.cameraShots);
  if (key == "cards") return count(s.cards);
  if (key == "first_tick") return count(s.firstTick);
  if (key == "end_tick") return count(s.endTick);
  if (key == "all_track_rows") return count(s.allTrackRows);
  if (key == "views") return count(s.views);
  if (key == "shot_tables") return count(s.shotTables);
  if (key == "city_blocks") return count(s.cityBlocks);
  if (key == "city_sky_records") return count(s.citySkyRecords);
  if (key == "city_sky_distinct") return count(s.citySkiesDistinct);
  if (key == "city_nodes") return count(s.cityNodes);
  if (key == "city_nodes_different") return count(s.cityNodesDifferent);
  if (key == "city_segments_different") return count(s.citySegmentsDifferent);
  if (key == "city_digest") return core::toHex16(s.cityDigest);
  if (key == "camera_digest") return core::toHex16(s.cameraDigest);
  return {};
}

}  // namespace

int runCinematicSurvey(std::span<const std::string_view> args) {
  const char* usage = "usage: kamatatool cinematic-survey <disc: CHD or folder> [--threads N] [--expect key=value]...\n";
  SurveyOptions options;
  if (!parseSurveyOptions(args, usage, options)) return kExitError;

  auto game = assets::GameFiles::open(options.disc);
  if (!game.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str());
    return kExitError;
  }
  auto bytes = assets::readWholeFile(game.value->files(), game.value->release().bootExecutable);
  if (!bytes.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", bytes.error.c_str());
    return kExitError;
  }
  auto image = assets::ExecutableImage::parse(std::move(bytes.value));
  if (!image.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", image.error.c_str());
    return kExitError;
  }
  const assets::CinematicSurvey s = assets::surveyCinematic(game.value->archive(), image.value, game.value->release(), options.threads);
  std::printf("script             %u steps, %u shots (%u camera, %u cards)\n", s.scriptSteps, s.shots, s.cameraShots, s.cards);
  std::printf("timeline           first tick %u, End step at %u, the title from %u\n", s.firstTick, s.endTick, s.nextModeTick);
  std::printf("camera rows        %u played, %u in all 32 tracks; 3D ticks %u\n", s.cameraRows, s.allTrackRows, s.threeDTicks);
  std::printf("shot tables        %u views, %u shots each\n", s.views, s.shotTables);
  std::printf("city               %u blocks in 10 models, %u sky records (%u distinct), %u nodes (%u differ from group 2's, %u segments)\n", s.cityBlocks, s.citySkyRecords, s.citySkiesDistinct, s.cityNodes, s.cityNodesDifferent,
              s.citySegmentsDifferent);
  std::printf("digests            city %s, cameras %s\n", core::toHex16(s.cityDigest).c_str(), core::toHex16(s.cameraDigest).c_str());
  bool anchorsHold = true;
  for (const assets::CinematicAnchor& a : s.anchors) {
    std::printf("anchor %-14s measured %5llu, found %5llu  %s\n", a.name.c_str(), static_cast<unsigned long long>(a.measured), static_cast<unsigned long long>(a.found), a.equal() ? "equal" : "DIFFERS");
    anchorsHold = anchorsHold && a.equal();
  }
  std::printf("problems           %zu\n", s.problems.size());
  for (const std::string& problem : s.problems) std::printf("  %s\n", problem.c_str());

  return options.expectations.check([&](const std::string& key) { return figure(s, key); }, s.problems.empty() && anchorsHold && s.anchors.size() == 12 ? kExitOk : kExitDiffers);
}

}  // namespace kamata::tool
