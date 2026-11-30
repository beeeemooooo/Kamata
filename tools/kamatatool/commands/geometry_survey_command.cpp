#include "commands/geometry_survey_command.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "assets/geometry/geometry_survey.h"
#include "command.h"
#include "core/hash.h"
#include "survey_options.h"

namespace kamata::tool {
namespace {

std::uint64_t countLifted(const std::vector<assets::geometry::SurveyedFile>& files) {
  return static_cast<std::uint64_t>(std::count_if(files.begin(), files.end(), [](const auto& f) { return f.lifted; }));
}

assets::geometry::GeometryCounts total(const assets::geometry::GeometrySurvey& s) {
  assets::geometry::GeometryCounts all;
  for (const auto& f : s.courses) all.add(f.counts);
  for (const auto& f : s.cars) all.add(f.counts);
  return all;
}

// The value of a survey figure as text, or empty for a key the survey does not have.
std::string figure(const assets::geometry::GeometrySurvey& s, const std::string& key) {
  if (key == "courses") return std::to_string(s.courses.size());
  if (key == "courses_lifted") return std::to_string(countLifted(s.courses));
  if (key == "cars") return std::to_string(s.cars.size());
  if (key == "cars_lifted") return std::to_string(countLifted(s.cars));
  if (key == "vertices") return std::to_string(total(s).vertices);
  if (key == "triangles") return std::to_string(total(s).triangles);
  if (key == "trail_records") return std::to_string(total(s).trailRecords);
  if (key == "digest") return core::toHex16(s.digest);
  return {};
}

void printFiles(const char* label, const std::vector<assets::geometry::SurveyedFile>& files) {
  for (const auto& f : files) {
    std::printf("%s %4u  %s  vertices %9llu  triangles %9llu  ranges %7llu  billboards %7llu in %5llu  redraws %5llu  flips %5llu  glows %6llu  sprites %5llu%s\n", label, f.entry,
                core::toHex16(f.hash).c_str(), static_cast<unsigned long long>(f.counts.vertices), static_cast<unsigned long long>(f.counts.triangles),
                static_cast<unsigned long long>(f.counts.ranges), static_cast<unsigned long long>(f.counts.billboards), static_cast<unsigned long long>(f.counts.billboardBatches),
                static_cast<unsigned long long>(f.counts.redraws), static_cast<unsigned long long>(f.counts.flips),
                static_cast<unsigned long long>(f.counts.glowPoints), static_cast<unsigned long long>(f.counts.sprites), f.lifted ? "" : "  NOT LIFTED");
  }
}

}  // namespace

int runGeometrySurvey(std::span<const std::string_view> args) {
  const char* usage = "usage: kamatatool geometry-survey <disc: CHD or folder> [--threads N] [--expect key=value]...\n";
  SurveyOptions options;
  if (!parseSurveyOptions(args, usage, options)) return kExitError;
  const unsigned threads = options.threads;

  const auto started = std::chrono::steady_clock::now();
  const auto surveyed = assets::geometry::surveyGeometry(std::filesystem::path(options.disc), threads);
  const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
  if (!surveyed.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", surveyed.error.c_str());
    return kExitError;
  }
  const auto& s = surveyed.value;
  printFiles("course", s.courses);
  printFiles("car   ", s.cars);
  std::printf("courses       %s of %zu lifted\n", figure(s, "courses_lifted").c_str(), s.courses.size());
  std::printf("car models    %s of %zu lifted\n", figure(s, "cars_lifted").c_str(), s.cars.size());
  std::printf("vertices      %s\n", figure(s, "vertices").c_str());
  std::printf("triangles     %s\n", figure(s, "triangles").c_str());
  std::printf("digest        %s\n", figure(s, "digest").c_str());
  std::printf("trail records %s\n", figure(s, "trail_records").c_str());
  std::printf("problems     %zu\n", s.problems.size());
  for (const std::string& problem : s.problems) std::printf("  %s\n", problem.c_str());
  std::printf("timing        %.3f s lift on %u thread(s)\n", seconds, threads);

  return options.expectations.check([&s](const std::string& key) { return figure(s, key); }, s.problems.empty() ? kExitOk : kExitDiffers);
}

}  // namespace kamata::tool
