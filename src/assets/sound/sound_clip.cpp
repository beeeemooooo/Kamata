#include "assets/sound/sound_clip.h"

#include <string>
#include <utility>

#include "assets/r5_pack.h"
#include "assets/sound/sound_stream.h"

namespace kamata::assets {

core::Outcome<SoundClip> decodeSoundClip(std::span<const std::uint8_t> bytes) {
  using Result = core::Outcome<SoundClip>;
  auto stream = decodeWholeStream(bytes, 1);
  if (!stream.ok()) return Result::failure(stream.error);
  return Result::success({.frames = std::move(stream.value.frames[0]), .flags = std::move(stream.value.flags[0])});
}

core::Outcome<std::vector<SoundClip>> decodeSoundClipPack(std::span<const std::uint8_t> pack) {
  using Result = core::Outcome<std::vector<SoundClip>>;
  const auto count = r5PackSectionCount(pack);
  if (!count.ok()) return Result::failure(count.error);
  std::vector<SoundClip> clips;
  clips.reserve(count.value);
  for (std::uint32_t i = 0; i < count.value; ++i) {
    const auto section = r5PackSection(pack, i);
    if (!section.ok()) return Result::failure("section " + std::to_string(i) + ": " + section.error);
    auto clip = decodeSoundClip(section.value);
    if (!clip.ok()) return Result::failure("section " + std::to_string(i) + ": " + clip.error);
    clips.push_back(std::move(clip.value));
  }
  return Result::success(std::move(clips));
}

}  // namespace kamata::assets
