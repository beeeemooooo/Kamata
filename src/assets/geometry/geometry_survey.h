#pragma once
// The survey of the geometry on a disc: every course and every car model of the release lifted, checked, counted and hashed.
// The counts are what the gate of K2 asserts ("every model N of N decodes"), the hashes what it asserts stable across thread
// counts.
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "assets/archive_survey.h"
#include "assets/geometry/geometry_file.h"

namespace kamata::assets::geometry {

struct SurveyedFile : LiftedFile {
  std::uint16_t entry = 0;
};

struct GeometrySurvey {
  std::vector<SurveyedFile> courses;  // in the release's course order
  std::vector<SurveyedFile> cars;     // by model number
  std::uint64_t digest = 0;           // the hash of the hashes, courses then cars, in index order
  std::vector<std::string> problems;  // every problem of every file, with its entry
};

// Lifts every course and car model of the games `open` makes, on `threads` threads: the files are cut into fixed blocks by
// size, each thread opens its own game, the results are reduced in index order. Fails when a game cannot be opened or the level-of-detail
// tables cannot be read; a file that does not lift is a problem in its row.
core::Outcome<GeometrySurvey> surveyGeometry(const GameOpener& open, unsigned threads);
core::Outcome<GeometrySurvey> surveyGeometry(const std::filesystem::path& disc, unsigned threads);

}  // namespace kamata::assets::geometry
