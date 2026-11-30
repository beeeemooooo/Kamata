#pragma once
// The survey of the opening cinematic's data (docs/formats/CINEMATIC.md): the script and the per-shot tables read from the executable, the city pack and the character pack's camera tracks read from the archive, the
// timeline made of them, and the anchors the study measured on the running game (docs/behaviour/cinematic.md 1) checked against it. What `kamatatool cinematic-survey` prints and its disc test asserts.
#include <cstdint>
#include <string>
#include <vector>

#include "assets/executable_image.h"
#include "assets/r5_archive.h"
#include "assets/release.h"

namespace kamata::assets {

// One measured tick (or count) of the running game and what the timeline says of it.
struct CinematicAnchor {
  std::string name;
  std::uint64_t measured = 0;
  std::uint64_t found = 0;
  bool equal() const { return measured == found; }
};

struct CinematicSurvey {
  std::uint32_t scriptSteps = 0;
  std::uint32_t shots = 0;       // the shots the script plays
  std::uint32_t cameraShots = 0;
  std::uint32_t cards = 0;
  std::uint32_t firstTick = 0;
  std::uint32_t endTick = 0;
  std::uint32_t nextModeTick = 0;
  std::uint32_t cameraRows = 0;     // the rows of the played tracks
  std::uint32_t allTrackRows = 0;   // ... and of all 32 (the unplayed section 0x7F adds 10)
  std::uint32_t threeDTicks = 0;    // rows plus pre-roll: the runs of `0x233240` (the study counts 2,549 "grade calls"; the grade runs only after the pre-roll, so its own count is `cameraRows`, docs/behaviour/cinematic.md 1.4)
  std::uint32_t views = 0;          // the views with tables, and
  std::uint32_t shotTables = 0;     // the shots with a depth-of-field and a grade record in each
  std::uint32_t cityBlocks = 0;     // the blocks of the ten models
  std::uint32_t citySkyRecords = 0;
  std::uint32_t citySkiesDistinct = 0;  // distinct byte contents among the ten sky sections (the disc's are all one)
  std::uint32_t cityNodes = 0;
  std::uint32_t cityNodesDifferent = 0;     // nodes whose point or lane points differ from group 2's pack (the pack at `entries.coursePackFirst + 2`)
  std::uint32_t citySegmentsDifferent = 0;
  std::uint64_t cityDigest = 0;     // FNV-1a over the ten models' and skies' geometry hashes
  std::uint64_t cameraDigest = 0;   // FNV-1a over every track's rows, by bits
  std::vector<CinematicAnchor> anchors;  // the study's nine anchors and the two totals
  std::vector<std::string> problems;
};

// Reads everything the cinematic's part 1 reads and lifts the city on `threads` threads. A part that fails is a problem and stops the survey at that point.
CinematicSurvey surveyCinematic(R5Archive& archive, const ExecutableImage& image, const ReleaseInfo& release, unsigned threads);

}  // namespace kamata::assets
