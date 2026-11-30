// The stream and clip readers (src/assets/sound/sound_stream.h, sound_clip.h) over made-up bytes: the interleave of two and four channels, one decoder history per channel,
// progressive decoding equal to whole decoding, the flags handed out as data, packs of clips and every refusal. No byte of the game is in it; the real streams and clips are
// read by the disc test of the survey (`kamatatool sound-survey`).
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/sound/sound_clip.h"
#include "assets/sound/sound_stream.h"
#include "check.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

using Bytes = std::vector<std::uint8_t>;

// A block with no predictor, the scale 12 (a difference is its own value) and `first` as its first difference; the rest zero.
std::array<std::uint8_t, kSampleBlockBytes> block(std::uint8_t first, std::uint8_t flags) {
  std::array<std::uint8_t, kSampleBlockBytes> out{};
  out[0] = 12;
  out[1] = flags;
  out[2] = first;
  return out;
}

// `rows` rows of `channels` runs. The block b of channel c carries the first difference (c + 1) in its first frame when b is odd and 0 when it is even, and the flags
// `10 * c + b` (as a mark only: the reader does not read them).
Bytes makeStream(std::uint32_t channels, std::size_t rows) {
  Bytes out;
  for (std::size_t row = 0; row < rows; ++row) {
    for (std::uint32_t c = 0; c < channels; ++c) {
      for (std::size_t b = 0; b < kStreamBlocksPerRun; ++b) {
        const std::size_t number = row * kStreamBlocksPerRun + b;
        const auto one = block(number % 2 == 1 ? static_cast<std::uint8_t>(c + 1) : 0, static_cast<std::uint8_t>(10 * c + number % 16));
        out.insert(out.end(), one.begin(), one.end());
      }
    }
  }
  return out;
}

void deinterleavesChannels() {
  for (const std::uint32_t channels : {1u, 2u, 4u}) {
    const Bytes bytes = makeStream(channels, 3);
    const auto pcm = decodeWholeStream(bytes, channels);
    CHECK(pcm.ok() && pcm.value.frames.size() == channels && pcm.value.flags.size() == channels);
    if (!pcm.ok()) continue;
    for (std::uint32_t c = 0; c < channels; ++c) {
      const std::size_t blocks = 3 * kStreamBlocksPerRun;
      CHECK(pcm.value.frames[c].size() == blocks * kSampleBlockFrames && pcm.value.flags[c].size() == blocks);
      for (std::size_t b = 0; b < blocks; ++b) {
        // The channel's own blocks, in order: the first frame of an odd block is the channel's number; the frames after it are the same (no predictor, no more differences).
        CHECK(pcm.value.frames[c][b * kSampleBlockFrames] == (b % 2 == 1 ? static_cast<std::int16_t>(c + 1) : 0));
        CHECK(pcm.value.flags[c][b] == static_cast<std::uint8_t>(10 * c + b % 16));
      }
    }
  }
}

// A predictor that carries frames over, so a decoder that lost the history at a call's edge or mixed channels would show.
Bytes makePredictedStream(std::uint32_t channels, std::size_t rows) {
  Bytes out = makeStream(channels, rows);
  for (std::size_t block = 0; block < out.size() / kSampleBlockBytes; ++block) out[block * kSampleBlockBytes] = 0x2C;  // predictor 2, scale 12
  return out;
}

void progressiveEqualsWhole() {
  for (const std::uint32_t channels : {2u, 4u}) {
    const Bytes bytes = makePredictedStream(channels, 3);
    const auto whole = decodeWholeStream(bytes, channels);
    CHECK(whole.ok());
    auto decoder = SoundStreamDecoder::open(bytes, channels);
    CHECK(decoder.ok() && decoder.value.channels() == channels && decoder.value.blocksPerChannel() == 3 * kStreamBlocksPerRun);
    if (!whole.ok() || !decoder.ok()) continue;
    StreamPcm joined;
    joined.frames.resize(channels);
    joined.flags.resize(channels);
    // Pieces of 5 blocks cut across the runs of 16; the last is short.
    while (decoder.value.blocksLeft() > 0) {
      const auto piece = decoder.value.decodeNext(5);
      CHECK(piece.ok());
      if (!piece.ok()) break;
      for (std::uint32_t c = 0; c < channels; ++c) {
        joined.frames[c].insert(joined.frames[c].end(), piece.value.frames[c].begin(), piece.value.frames[c].end());
        joined.flags[c].insert(joined.flags[c].end(), piece.value.flags[c].begin(), piece.value.flags[c].end());
      }
    }
    CHECK(joined.frames == whole.value.frames && joined.flags == whole.value.flags);
    const auto none = decoder.value.decodeNext(5);
    CHECK(none.ok() && none.value.frames[0].empty() && none.value.flags[0].empty());
  }
}

void keepsOneHistoryPerChannel() {
  // Channel 0 ends its first block high, channel 1 stays silent; with a predictor, channel 1 must not see channel 0's frames.
  Bytes bytes(2 * kStreamInterleaveBytes, 0);
  const auto loud = block(7, 0);
  std::copy(loud.begin(), loud.end(), bytes.begin());
  bytes[0] = 0x2C;
  const auto quiet = block(0, 0);
  std::copy(quiet.begin(), quiet.end(), bytes.begin() + kStreamInterleaveBytes);
  bytes[kStreamInterleaveBytes] = 0x2C;
  const auto pcm = decodeWholeStream(bytes, 2);
  CHECK(pcm.ok() && pcm.value.frames[0][0] == 7 && pcm.value.frames[1][0] == 0 && pcm.value.frames[1][kSampleBlockFrames - 1] == 0);
}

bool refusedStream(const Bytes& bytes, std::uint32_t channels, const char* part) {
  const auto result = decodeWholeStream(bytes, channels);
  if (result.ok()) return false;
  if (result.error.find(part) == std::string::npos) std::printf("refused with '%s', expected a mention of '%s'\n", result.error.c_str(), part);
  return result.error.find(part) != std::string::npos;
}

void refusesWhatIsNotAStream() {
  CHECK(refusedStream(makeStream(2, 1), 0, "no channel"));
  CHECK(refusedStream({}, 2, "empty"));
  CHECK(refusedStream(makeStream(2, 1), 4, "whole rows"));  // two channels' row read as four
  Bytes ragged = makeStream(2, 1);
  ragged.push_back(0);
  CHECK(refusedStream(ragged, 2, "whole rows"));
  // A block the decoder refuses names its channel and its number: the third block of channel 1.
  Bytes bad = makeStream(2, 1);
  bad[kStreamInterleaveBytes + 2 * kSampleBlockBytes] = 0x70;
  CHECK(refusedStream(bad, 2, "channel 1, block 2: the predictor 7"));
  CHECK(!SoundStreamDecoder::open({}, 2).ok());
}

void readsAClipAndAPack() {
  const Bytes one = makeStream(1, 2);
  const auto clip = decodeSoundClip(one);
  CHECK(clip.ok() && clip.value.frames.size() == 2 * kStreamBlocksPerRun * kSampleBlockFrames && clip.value.flags.size() == 2 * kStreamBlocksPerRun);
  CHECK(clip.ok() && clip.value.frames[kSampleBlockFrames] == 1 && clip.value.flags[3] == 3);
  CHECK(!decodeSoundClip({}).ok());
  CHECK(!decodeSoundClip(Bytes(kStreamInterleaveBytes + 16, 0)).ok());

  // A pack: the count, the offsets of two sections of one and two runs, then the sections.
  const Bytes a = makeStream(1, 1), b = makeStream(1, 2);
  Bytes pack(12, 0);
  pack[0] = 2;
  pack[4] = 12;
  pack[8] = static_cast<std::uint8_t>(12 + a.size());
  pack[9] = static_cast<std::uint8_t>((12 + a.size()) >> 8);
  pack.insert(pack.end(), a.begin(), a.end());
  pack.insert(pack.end(), b.begin(), b.end());
  const auto clips = decodeSoundClipPack(pack);
  CHECK(clips.ok() && clips.value.size() == 2 && clips.value[0].frames.size() == kStreamBlocksPerRun * kSampleBlockFrames && clips.value[1].frames.size() == 2 * kStreamBlocksPerRun * kSampleBlockFrames);

  // A section that is not whole runs is named.
  Bytes ragged = pack;
  ragged.push_back(0);
  const auto refused = decodeSoundClipPack(ragged);
  CHECK(!refused.ok() && refused.error.find("section 1") != std::string::npos && refused.error.find("whole rows") != std::string::npos);
  CHECK(!decodeSoundClipPack(Bytes{1, 0, 0}).ok());
}

}  // namespace

int main() {
  deinterleavesChannels();
  progressiveEqualsWhole();
  keepsOneHistoryPerChannel();
  refusesWhatIsNotAStream();
  readsAClipAndAPack();
  if (g_failures != 0) std::printf("%d checks failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
