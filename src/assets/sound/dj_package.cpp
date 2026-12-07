#include "assets/sound/dj_package.h"

#include <string>

#include "assets/sound/sound_stream.h"

namespace kamata::assets {

namespace {

std::uint32_t wordAt(std::span<const std::uint8_t> bytes, std::size_t at) {
  return static_cast<std::uint32_t>(bytes[at]) | static_cast<std::uint32_t>(bytes[at + 1]) << 8 | static_cast<std::uint32_t>(bytes[at + 2]) << 16 | static_cast<std::uint32_t>(bytes[at + 3]) << 24;
}

}  // namespace

core::Outcome<std::vector<DjClip>> readDjPackageHead(std::span<const std::uint8_t> head, std::uint64_t entryBytes) {
  using Result = core::Outcome<std::vector<DjClip>>;
  if (head.size() < kDjPackageHeadBytes) return Result::failure("the DJ package's head is " + std::to_string(head.size()) + " bytes, not " + std::to_string(kDjPackageHeadBytes));
  std::vector<DjClip> clips;
  clips.reserve(kDjClipCount);
  for (std::size_t i = 0; i < kDjClipCount; ++i) {
    const std::uint32_t first = wordAt(head, 4 + 4 * i), end = wordAt(head, 8 + 4 * i);
    const std::string which = "the DJ package's clip " + std::to_string(i);
    if (end <= first) return Result::failure(which + " ends before it starts");
    if (end > entryBytes) return Result::failure(which + " ends past the entry");
    if ((end - first) % kStreamInterleaveBytes != 0) return Result::failure(which + " is not whole runs of 0x100 bytes");
    clips.push_back({first, end - first});
  }
  return Result::success(std::move(clips));
}

}  // namespace kamata::assets
