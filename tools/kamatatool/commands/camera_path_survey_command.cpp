#include "commands/camera_path_survey_command.h"

#include <cstdio>
#include <string>

#include "assets/camera_path_survey.h"
#include "assets/game_files.h"
#include "command.h"
#include "core/hash.h"
#include "survey_options.h"

namespace kamata::tool {
namespace {

std::string count(std::uint64_t value) { return std::to_string(value); }

// The value of a survey figure as text, or empty for a key the survey does not have.
std::string figure(const assets::CameraPathSurvey& s, const std::string& key) {
  if (key == "entries") return count(s.entries);
  if (key == "parsed") return count(s.parsed);
  if (key == "selector") return count(s.selectorWords);
  if (key == "selector_distinct") return count(s.selectorDistinct);
  if (key == "intro_shots") return count(s.introShots);
  if (key == "intros_of_five") return count(s.introsOfFiveShots);
  if (key == "length_720") return count(s.introsOf720);
  if (key == "length_712") return count(s.introsOf712);
  if (key == "length_719") return count(s.introsOf719);
  if (key == "length_other") return count(s.introsOfOther);
  if (key == "end_frames") return count(s.endFrames);
  if (key == "demo_shots") return count(s.demoShots);
  for (std::size_t kind = 0; kind < s.shotKinds.size(); ++kind) {
    if (key == "shot_kind_" + std::to_string(kind)) return count(s.shotKinds[kind]);
  }
  for (std::size_t kind = 0; kind < s.pointKinds.size(); ++kind) {
    if (key == "point_kind_" + std::to_string(kind)) return count(s.pointKinds[kind]);
  }
  if (key == "intro_effects") return count(s.introEffects);
  if (key == "intro_dof") return count(s.introDepthOfField);
  if (key == "intro_shakes") return count(s.introShakes);
  if (key == "demo_shakes") return count(s.demoShakes);
  if (key == "digest") return core::toHex16(s.digest);
  return {};
}

}  // namespace

int runCameraPathSurvey(std::span<const std::string_view> args) {
  const char* usage = "usage: kamatatool camera-path-survey <disc: CHD or folder> [--expect key=value]...\n";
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
  const assets::CameraPathSurvey s = assets::surveyCameraPaths(game.value->archive(), image.value, game.value->release());
  std::printf("entries            %u\n", s.entries);
  std::printf("parsed             %u of %u\n", s.parsed, s.entries);
  std::printf("selector           %u words, %u distinct entries\n", s.selectorWords, s.selectorDistinct);
  std::printf("intros of 5 shots  %u\n", s.introsOfFiveShots);
  std::printf("intro shots        %llu (end frames in step with the durations: %llu)\n", static_cast<unsigned long long>(s.introShots), static_cast<unsigned long long>(s.endFrames));
  std::printf("intro lengths      720: %u, 712: %u, 719: %u, other: %u\n", s.introsOf720, s.introsOf712, s.introsOf719, s.introsOfOther);
  std::printf("demo shots         %llu\n", static_cast<unsigned long long>(s.demoShots));
  std::printf("shot kinds         0: %llu, 1: %llu, 2: %llu, 3: %llu\n", static_cast<unsigned long long>(s.shotKinds[0]), static_cast<unsigned long long>(s.shotKinds[1]),
              static_cast<unsigned long long>(s.shotKinds[2]), static_cast<unsigned long long>(s.shotKinds[3]));
  std::printf("intro point kinds  0: %llu, 1: %llu, 2: %llu, 3: %llu, 4: %llu\n", static_cast<unsigned long long>(s.pointKinds[0]), static_cast<unsigned long long>(s.pointKinds[1]),
              static_cast<unsigned long long>(s.pointKinds[2]), static_cast<unsigned long long>(s.pointKinds[3]), static_cast<unsigned long long>(s.pointKinds[4]));
  std::printf("intro effects      %llu (depth of field %llu, shake %llu); demo shakes %llu\n", static_cast<unsigned long long>(s.introEffects), static_cast<unsigned long long>(s.introDepthOfField),
              static_cast<unsigned long long>(s.introShakes), static_cast<unsigned long long>(s.demoShakes));
  std::printf("digest             %s\n", core::toHex16(s.digest).c_str());
  std::printf("problems           %zu\n", s.problems.size());
  for (const std::string& problem : s.problems) std::printf("  %s\n", problem.c_str());

  return options.expectations.check([&](const std::string& key) { return figure(s, key); }, s.problems.empty() ? kExitOk : kExitDiffers);
}

}  // namespace kamata::tool
