#pragma once
// Which camera-path file a race plays (docs/formats/CAMERA_PATH.md 1): the table the game's loader (`0x240FF0`) indexes by direction, course group and sub, read once from the user's
// executable through the release row (`CameraPathRelease`). What a file holds is `camera_path.h`'s.
#include <cstdint>
#include <vector>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets {

// The table as a value: one archive entry number per word, the first direction's groups and then the other's. Every word is one of the release's camera-path entries.
struct CameraPathSelector {
  std::vector<std::uint32_t> words;
  std::uint32_t groups = 0;
  std::uint32_t subsPerGroup = 0;

  // The archive entry of the camera-path file of a race. The game's own clamps: a group or sub past the table (a negative one too: the game compares them unsigned) is read as 0, and any
  // direction but 0 is the table's second half.
  std::uint32_t entryOf(std::int32_t group, std::int32_t courseSub, std::int32_t direction) const;
};

// Reads the table from the executable. Fails for a release row that has no table, a table the executable's file bytes do not hold, or a word that is not one of the release's camera-path entries.
core::Outcome<CameraPathSelector> readCameraPathSelector(const ExecutableImage& image, const ReleaseInfo& release);

}  // namespace kamata::assets
