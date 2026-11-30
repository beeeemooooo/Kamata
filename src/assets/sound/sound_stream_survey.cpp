#include "assets/sound/sound_stream_survey.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

#include "assets/sound/sound_clip.h"
#include "assets/sound/sound_stream.h"
#include "core/hash.h"

namespace kamata::assets {
namespace {

// The survey pulls a stream through the decoder in pieces of this many blocks, as the player will, and not whole. Not a multiple of the run of 16 on purpose.
constexpr std::size_t kChunkBlocks = 1000;

// The values are hashed as this machine holds them, little-endian on every machine the program builds for.
void digestChannel(const std::vector<std::int16_t>& frames, const std::vector<std::uint8_t>& flags, std::uint64_t& digest) {
  digest = core::fnv1a64(frames.data(), frames.size() * sizeof(std::int16_t), digest);
  digest = core::fnv1a64(flags.data(), flags.size(), digest);
}

// Whether a channel starts with a block of silence, as every channel of the disc does.
bool startsWithSilence(const std::vector<std::int16_t>& frames) {
  const auto first = frames.begin();
  return frames.size() >= kSampleBlockFrames && std::all_of(first, first + kSampleBlockFrames, [](std::int16_t v) { return v == 0; });
}

// The whole stream, decoded chunk by chunk and joined.
core::Outcome<StreamPcm> decodeInChunks(std::span<const std::uint8_t> bytes, std::uint32_t channels) {
  using Result = core::Outcome<StreamPcm>;
  auto decoder = SoundStreamDecoder::open(bytes, channels);
  if (!decoder.ok()) return Result::failure(decoder.error);
  StreamPcm joined;
  joined.frames.resize(channels);
  joined.flags.resize(channels);
  while (decoder.value.blocksLeft() > 0) {
    const auto chunk = decoder.value.decodeNext(kChunkBlocks);
    if (!chunk.ok()) return Result::failure(chunk.error);
    for (std::uint32_t c = 0; c < channels; ++c) {
      joined.frames[c].insert(joined.frames[c].end(), chunk.value.frames[c].begin(), chunk.value.frames[c].end());
      joined.flags[c].insert(joined.flags[c].end(), chunk.value.flags[c].begin(), chunk.value.flags[c].end());
    }
  }
  return Result::success(std::move(joined));
}

class Surveyor {
 public:
  Surveyor(R5Archive& archive, SoundStreamSurvey& survey) : archive_(archive), survey_(survey) {}

  void stream(std::uint32_t entry, std::uint32_t channels) {
    const auto bytes = read(entry);
    if (!bytes) return;
    const auto pcm = decodeInChunks(*bytes, channels);
    if (!pcm.ok()) return problem(entry, pcm.error);
    for (std::size_t c = 0; c < channels; ++c) {
      if (!startsWithSilence(pcm.value.frames[c])) return problem(entry, "channel " + std::to_string(c) + " does not start with a block of zeros");
    }
    ++survey_.streams;
    survey_.streamChannels += channels;
    for (std::size_t c = 0; c < channels; ++c) {
      survey_.streamFrames += pcm.value.frames[c].size();
      digestChannel(pcm.value.frames[c], pcm.value.flags[c], survey_.pcmDigest);
    }
  }

  void clipEntry(std::uint32_t entry) {
    const auto bytes = read(entry);
    if (!bytes) return;
    const auto clip = decodeSoundClip(*bytes);
    if (!clip.ok()) return problem(entry, clip.error);
    if (!startsWithSilence(clip.value.frames)) return problem(entry, "does not start with a block of zeros");
    digestClip(clip.value);
    ++survey_.clipEntries;
  }

  void clipPack(std::uint32_t entry) {
    const auto bytes = read(entry);
    if (!bytes) return;
    const auto clips = decodeSoundClipPack(*bytes);
    if (!clips.ok()) return problem(entry, clips.error);
    for (std::size_t i = 0; i < clips.value.size(); ++i) {
      if (!startsWithSilence(clips.value[i].frames)) return problem(entry, "section " + std::to_string(i) + " does not start with a block of zeros");
      digestClip(clips.value[i]);
      ++survey_.packedClips;
    }
    ++survey_.clipPacks;
  }

 private:
  // The entry's bytes, or a problem in the survey and nothing.
  std::optional<std::vector<std::uint8_t>> read(std::uint32_t entry) {
    auto bytes = archive_.readUnpacked(entry);
    if (!bytes.ok()) {
      problem(entry, bytes.error);
      return std::nullopt;
    }
    return std::move(bytes.value);
  }

  void digestClip(const SoundClip& clip) {
    survey_.clipFrames += clip.frames.size();
    digestChannel(clip.frames, clip.flags, survey_.pcmDigest);
  }

  void problem(std::uint32_t entry, const std::string& text) { survey_.problems.push_back("entry " + std::to_string(entry) + ": " + text); }

  R5Archive& archive_;
  SoundStreamSurvey& survey_;
};

}  // namespace

SoundStreamSurvey surveySoundStreams(R5Archive& archive, const ReleaseInfo& release) {
  SoundStreamSurvey survey;
  survey.pcmDigest = core::kFnvOffset;
  Surveyor surveyor(archive, survey);
  const SoundRelease& sound = release.sound;
  for (std::uint32_t i = 0; i < sound.streamEntryCount; ++i) {
    const std::uint32_t entry = sound.firstStreamEntry + i;
    surveyor.stream(entry, sound.streamChannels(entry));
  }
  for (std::uint32_t i = 0; i < sound.clipEntryCount; ++i) surveyor.clipEntry(sound.firstClipEntry + i);
  for (const std::uint32_t entry : sound.clipPackEntries) surveyor.clipPack(entry);
  return survey;
}

}  // namespace kamata::assets
