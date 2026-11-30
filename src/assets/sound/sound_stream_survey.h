#pragma once
// The survey of the disc's streams and clips (docs/formats/SOUND_STREAM.md 5): every stream entry and every clip of the release read from the archive and decoded, with the
// channel count of each checked by the zero block each channel starts with. The counts are what the disc test asserts.
#include <cstdint>
#include <string>
#include <vector>

#include "assets/r5_archive.h"
#include "assets/release.h"

namespace kamata::assets {

struct SoundStreamSurvey {
  std::uint32_t streams = 0;             // stream entries decoded with nothing wrong
  std::uint32_t streamChannels = 0;      // their channels together
  std::uint64_t streamFrames = 0;        // their frames, every channel counted
  std::uint32_t clipEntries = 0;         // single-entry clips decoded with nothing wrong
  std::uint32_t clipPacks = 0;           // packs of clips read
  std::uint32_t packedClips = 0;         // the clips the packs hold, all decoded
  std::uint64_t clipFrames = 0;          // the frames of every clip, single or packed
  std::uint64_t pcmDigest = 0;           // FNV-1a over each stream's and clip's channels: the frames, then the flags bytes, in entry (and section) order
  std::vector<std::string> problems;     // one per entry or section that failed, in order
};

// Reads every stream and clip. One that cannot be read or decoded, or whose channel does not start with a block of zeros (the sign of a wrong channel count), is a problem in
// the result and a figure that falls short of its total.
SoundStreamSurvey surveySoundStreams(R5Archive& archive, const ReleaseInfo& release);

}  // namespace kamata::assets
