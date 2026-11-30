#pragma once
// The survey of the camera-path files (docs/formats/CAMERA_PATH.md): the selector's table read from the executable, each of the release's camera-path entries read from the archive
// and parsed, and what the format page states counted over every shot. The counts are what the disc test asserts.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "assets/executable_image.h"
#include "assets/r5_archive.h"
#include "assets/release.h"

namespace kamata::assets {

struct CameraPathSurvey {
  std::uint32_t entries = 0;           // the camera-path entries the release names
  std::uint32_t parsed = 0;            // entries that parse
  std::uint32_t selectorWords = 0;     // the selector's words
  std::uint32_t selectorDistinct = 0;  // the entries the selector names, each counted once
  std::uint64_t introShots = 0;        // the shots of the intros (section 0)
  std::uint32_t introsOfFiveShots = 0; // intros of five shots
  std::uint32_t introsOf720 = 0;       // intros by length (the sum of their shots' durations)
  std::uint32_t introsOf712 = 0;
  std::uint32_t introsOf719 = 0;
  std::uint32_t introsOfOther = 0;
  std::uint64_t endFrames = 0;         // intro shots whose end frame is the running total of the durations
  std::uint64_t demoShots = 0;         // the shots of sections 1 to 3
  std::array<std::uint64_t, 4> shotKinds{};      // every shot of every section, by kind (moving is bit 0, the effects record bit 1)
  std::array<std::uint64_t, 5> pointKinds{};     // the points of the intros' keyframes, by kind (two a static shot, four a moving one)
  std::uint64_t introEffects = 0;      // intro shots with the effects record
  std::uint64_t introDepthOfField = 0; // ... of them with the depth of field on
  std::uint64_t introShakes = 0;       // ... with the shake on
  std::uint64_t demoShakes = 0;        // shots of sections 1 to 3 with the shake on
  std::uint64_t digest = 0;            // FNV-1a over each entry's number and bytes, in entry order
  std::vector<std::string> problems;   // one per entry that failed, in entry order
};

// Reads the selector and every camera-path entry. An entry that cannot be read or parsed is a problem in the result, and a figure that falls short of its total.
CameraPathSurvey surveyCameraPaths(R5Archive& archive, const ExecutableImage& image, const ReleaseInfo& release);

}  // namespace kamata::assets
