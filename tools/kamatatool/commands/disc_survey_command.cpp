#include "commands/disc_survey_command.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

#include "assets/archive_survey.h"
#include "command.h"
#include "core/hash.h"
#include "expectations.h"
#include "survey_options.h"

namespace kamata::tool {
namespace {

// The value of a survey figure as text, or empty for a key the survey does not have.
std::string figure(const assets::ArchiveSurvey& survey, const std::string& key) {
  if (key == "entries") return std::to_string(survey.entries);
  if (key == "located") return std::to_string(survey.located);
  if (key == "compressed") return std::to_string(survey.compressed);
  if (key == "decoded") return std::to_string(survey.decoded);
  if (key == "readable") return std::to_string(survey.readable);
  if (key == "digest") return core::toHex16(survey.digest);
  return {};
}

}  // namespace

int runDiscSurvey(std::span<const std::string_view> args) {
  const char* usage = "usage: kamatatool disc-survey <disc: CHD or folder> [--threads N] [--expect key=value]...\n";
  SurveyOptions options;
  if (!parseSurveyOptions(args, usage, options)) return kExitError;
  const std::string& disc = options.disc;
  const unsigned threads = options.threads;

  const auto started = std::chrono::steady_clock::now();
  const auto surveyed = assets::surveyArchive(disc, threads);
  const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
  if (!surveyed.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", surveyed.error.c_str());
    return kExitError;
  }
  const assets::ArchiveSurvey& s = surveyed.value;
  std::printf("entries       %u\n", s.entries);
  std::printf("located       %u of %u\n", s.located, s.entries);
  std::printf("compressed    %u\n", s.compressed);
  std::printf("decoded       %u of %u\n", s.decoded, s.compressed);
  std::printf("readable      %u of %u\n", s.readable, s.entries);
  std::printf("stored bytes  %llu\n", static_cast<unsigned long long>(s.storedBytes));
  std::printf("unpacked      %llu\n", static_cast<unsigned long long>(s.unpackedBytes));
  std::printf("digest        %s\n", core::toHex16(s.digest).c_str());
  std::printf("problems      %zu\n", s.problems.size());
  for (const std::string& problem : s.problems) std::printf("  %s\n", problem.c_str());
  std::printf("timing        %.3f s read and unpack on %u thread(s)\n", seconds, threads);

  return options.expectations.check([&s](const std::string& key) { return figure(s, key); }, s.problems.empty() ? kExitOk : kExitDiffers);
}

}  // namespace kamata::tool
