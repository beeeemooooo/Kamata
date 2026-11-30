#pragma once
// A clip of the disc (docs/formats/SOUND_STREAM.md 4): a stream of one channel, alone in an archive entry or as a section of a pack of clips. The reader is the stream
// reader's (sound_stream.h) with the clip's one channel; the clip's marks are kept as data and not read.
#include <cstdint>
#include <span>
#include <vector>

#include "core/outcome.h"

namespace kamata::assets {

struct SoundClip {
  std::vector<std::int16_t> frames;
  std::vector<std::uint8_t> flags;  // the flags byte of each block
};

// Decodes one clip. Fails for what the stream reader refuses with one channel: an empty clip, a size that is not whole runs of 0x100 bytes, a block the decoder refuses.
core::Outcome<SoundClip> decodeSoundClip(std::span<const std::uint8_t> bytes);

// Decodes every section of a pack of clips, in section order. Fails, naming the section, for a pack the pack reader refuses and a section that is not a clip.
core::Outcome<std::vector<SoundClip>> decodeSoundClipPack(std::span<const std::uint8_t> pack);

}  // namespace kamata::assets
