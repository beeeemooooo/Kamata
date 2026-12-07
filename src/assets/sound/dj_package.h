#pragma once
// The music player's DJ package (docs/status/k8/music-player.md 1): one archive entry (the executable names it in a word pair `{entry, -1}` that `0x2A3F70` hands to its loader) that holds the DJ's 70 clips back
// to back, each a stream of one channel (sound_stream.h). Its head is a count word, then 71 byte offsets from the entry's start: clip `i` is the bytes from offset `i` to offset `i + 1`. The game asks for
// clip `i` as sound id `0x1F4F + i` with its place and its length in blocks of 0x800 bytes (`((length - 1) >> 11) + 1`, `0x2A3F70`); the clips' bytes are not read here (the mixer streams them).
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::size_t kDjClipCount = 70;   // `0x2A3F70` makes 70 entries whatever the count word says
inline constexpr std::size_t kDjPackageHeadBytes = 4 + 4 * (kDjClipCount + 1);
inline constexpr std::uint32_t kDjBlockBytes = 0x800;

struct DjClip {
  std::uint32_t offset = 0;   // from the entry's start
  std::uint32_t bytes = 0;
  std::uint32_t blocks() const { return ((bytes - 1) >> 11) + 1; }   // as `0x2A3F70` counts them
};

// The clips of a package from its first `kDjPackageHeadBytes` bytes and the entry's size. Fails for a short head, a clip that is empty, ends before it starts or past the entry, or is not whole runs of
// 0x100 bytes (a stream of one channel), saying which.
core::Outcome<std::vector<DjClip>> readDjPackageHead(std::span<const std::uint8_t> head, std::uint64_t entryBytes);

}  // namespace kamata::assets
