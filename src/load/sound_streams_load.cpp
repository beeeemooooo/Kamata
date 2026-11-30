#include "load/sound_streams_load.h"

#include <array>

namespace kamata::load {
namespace {
constexpr std::uint32_t kEntryTable = 0x30C258;  // the US release's table of archive entries (D620): the first sector (from the archive's base) and the length in sectors of each entry
constexpr std::uint32_t kRowBytes = 16;

// The options' levels the music starts with: the words the game's options keep (the table at 0x1E36798, gp - 0x62E4 and gp - 0x62E0) as the oracle's state shows them at the first call of r4
// (the owner's race, tick 2512); the same words are in the other recordings' first calls [assumed: not compared]. Accepted debt (D671): the options' screens (K8) own them.
constexpr std::array<std::int32_t, 23> kTrackLevels = {0xFFFF, 0xFFFF, 0xD8EF, 0xCB66, 0xC340, 0xB055, 0xD8EF, 0xD2FF, 0xFFFF, 0xCB58, 0xB4C4, 0xD03E, 0xD34F, 0xA4E4, 0xFFFF, 0xEE48, 0xA5A8, 0xFFFF, 0xEE48, 0xFFFF, 0xFFFF, 0xC158, 0xFFFF};
constexpr std::int32_t kMusicLevel = 0xFFFF, kCueLevel = 0x7D00;
}  // namespace

sim::StreamOptions defaultStreamOptions() { return {kTrackLevels, kMusicLevel, kCueLevel}; }

core::Outcome<std::vector<sim::StreamExtent>> loadStreamExtents(const assets::ExecutableImage& image) {
  assets::ImageReader reader(image);
  std::vector<sim::StreamExtent> extents;
  extents.reserve(kStreamEntryCount);
  for (std::uint32_t entry = 0; entry < kStreamEntryCount; ++entry) {
    const std::uint32_t row = kEntryTable + kRowBytes * entry;
    extents.push_back({reader.s32(row), reader.s32(row + 4)});
  }
  if (const core::Status read = reader.status(); !read.ok()) return core::Outcome<std::vector<sim::StreamExtent>>::failure("the table of archive entries: " + read.error);
  return core::Outcome<std::vector<sim::StreamExtent>>::success(std::move(extents));
}

}  // namespace kamata::load
