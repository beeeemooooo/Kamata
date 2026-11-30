// The block decoder and the sample reader (src/assets/sound/sample_block.h, sound_sample.h) over made-up blocks: each predictor's arithmetic worked out by hand (docs/formats/SOUND_SAMPLE.md 2), the two frames a
// decoder carries from block to block, the flags, where a sample ends and loops, and every refusal. No byte of the game is in it; the real samples are decoded by the disc test
// of the survey (`kamatatool sound-survey`).
#include <array>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <string>
#include <vector>

#include "assets/sound/sample_block.h"
#include "assets/sound/sound_sample.h"
#include "check.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

using Block = std::array<std::uint8_t, kSampleBlockBytes>;
using Frames = std::array<std::int16_t, kSampleBlockFrames>;

// A block of the predictor and the scale whose first differences are `nibbles` (the rest zero).
Block block(std::uint8_t predictor, std::uint8_t scale, std::uint8_t flags, std::initializer_list<std::uint8_t> nibbles = {}) {
  Block out{};
  out[0] = static_cast<std::uint8_t>(predictor << 4 | scale);
  out[1] = flags;
  std::size_t index = 0;
  for (const std::uint8_t nibble : nibbles) {
    out[2 + index / 2] |= static_cast<std::uint8_t>(index % 2 == 0 ? nibble : nibble << 4);
    ++index;
  }
  return out;
}

Frames decodeOne(const Block& bytes) {
  SampleBlockDecoder decoder;
  Frames frames{};
  CHECK(decoder.decode(bytes, frames).ok());
  return frames;
}

std::vector<std::uint8_t> join(std::initializer_list<Block> blocks) {
  std::vector<std::uint8_t> out;
  for (const Block& b : blocks) out.insert(out.end(), b.begin(), b.end());
  return out;
}

bool refused(const std::vector<std::uint8_t>& bytes, const char* part) {
  const auto result = decodeEndedSample(bytes);
  if (result.ok()) return false;
  if (result.error.find(part) == std::string::npos) std::printf("refused with '%s', expected a mention of '%s'\n", result.error.c_str(), part);
  return result.error.find(part) != std::string::npos;
}

void decodesTheDifferences() {
  // No predictor: a frame is its difference, a signed four-bit number moved down by the scale. The low nibble of a byte comes first.
  const Frames whole = decodeOne(block(0, 12, 0, {1, 2, 7, 8, 0xF}));
  CHECK(whole[0] == 1 && whole[1] == 2 && whole[2] == 7 && whole[3] == -8 && whole[4] == -1 && whole[5] == 0 && whole[27] == 0);
  const Frames large = decodeOne(block(0, 0, 0, {7, 8, 1}));
  CHECK(large[0] == 28672 && large[1] == -32768 && large[2] == 4096);
  const Frames middle = decodeOne(block(0, 4, 0, {3, 0xD}));
  CHECK(middle[0] == 768 && middle[1] == -768);
}

void predictsFromTheFramesBefore() {
  // Predictor 1 takes 60/64 of the frame before, rounded by adding a half and shifting (so a negative value rounds down).
  const Frames one = decodeOne(block(1, 0, 0, {1}));
  CHECK(one[0] == 4096 && one[1] == 3840 && one[2] == 3600);
  const Frames negative = decodeOne(block(1, 0, 0, {0xF}));
  CHECK(negative[0] == -4096 && negative[1] == -3840);
  // Predictor 2 takes 115/64 of the frame before and -52/64 of the one before it.
  const Frames two = decodeOne(block(2, 0, 0, {1}));
  CHECK(two[0] == 4096 && two[1] == 7360 && two[2] == 9897);
  // Predictors 3 (98, -55) and 4 (122, -60).
  const Frames three = decodeOne(block(3, 0, 0, {1}));
  CHECK(three[0] == 4096 && three[1] == 6272 && three[2] == 6084);
  const Frames four = decodeOne(block(4, 0, 0, {1}));
  CHECK(four[0] == 4096 && four[1] == 7808 && four[2] == 11044);
  // A frame is kept within 16 bits, and the kept value is what the next frame is predicted from.
  const Frames clamped = decodeOne(block(1, 0, 0, {7, 7}));
  CHECK(clamped[0] == 28672 && clamped[1] == 32767 && clamped[2] == 30719);
}

void carriesTwoFramesAcrossBlocks() {
  SampleBlockDecoder decoder;
  Frames frames{};
  Block first = block(0, 0, 0);
  first[15] = 0x21;  // the last two differences: 1, then 2
  CHECK(decoder.decode(first, frames).ok());
  CHECK(frames[26] == 4096 && frames[27] == 8192);
  CHECK(decoder.decode(block(2, 0, 0), frames).ok());
  CHECK(frames[0] == 11392);  // (8192 * 115 - 4096 * 52 + 32) >> 6
}

void readsTheFlags() {
  SampleBlockDecoder decoder;
  Frames frames{};
  const auto none = decoder.decode(block(0, 0, 0), frames);
  CHECK(none.ok() && !none.value.end && !none.value.repeat && !none.value.loopStart);
  const auto all = decoder.decode(block(0, 0, 7), frames);
  CHECK(all.ok() && all.value.end && all.value.repeat && all.value.loopStart);
  const auto start = decoder.decode(block(0, 0, 4), frames);
  CHECK(start.ok() && !start.value.end && !start.value.repeat && start.value.loopStart);
  CHECK(!decoder.decode(block(5, 0, 0), frames).ok());
  CHECK(!decoder.decode(block(0, 13, 0), frames).ok());
}

void endsAndLoopsASample() {
  // A looped sample: the loop starts at the second block and the fourth ends it; the terminator after it is not part of the sample.
  const auto looped = decodeEndedSample(join({block(0, 0, 0), block(0, 12, 6, {5}), block(0, 12, 2, {6}), block(0, 12, 3, {7}), block(0, 0, 7)}));
  CHECK(looped.ok() && looped.value.frames.size() == 4 * kSampleBlockFrames);
  CHECK(looped.ok() && looped.value.loopStart && *looped.value.loopStart == kSampleBlockFrames);
  CHECK(looped.ok() && looped.value.frames[28] == 5 && looped.value.frames[56] == 6 && looped.value.frames[84] == 7);

  // A sample that plays once: its end block does not repeat, so a loop start before it means nothing.
  const auto once = decodeEndedSample(join({block(0, 0, 0), block(0, 12, 4, {5}), block(0, 12, 1, {6}), block(0, 0, 7)}));
  CHECK(once.ok() && once.value.frames.size() == 3 * kSampleBlockFrames && !once.value.loopStart);

  // The loop starts at the last block that says so.
  const auto later = decodeEndedSample(join({block(0, 0, 4), block(0, 0, 4), block(0, 0, 3)}));
  CHECK(later.ok() && later.value.loopStart && *later.value.loopStart == kSampleBlockFrames);

  std::vector<std::uint8_t> ragged = join({block(0, 0, 1)});
  ragged.push_back(0);
  CHECK(refused(ragged, "whole blocks"));
  CHECK(refused(join({block(0, 0, 0), block(0, 0, 4)}), "no block ends"));
  CHECK(refused({}, "no block ends"));
  CHECK(refused(join({block(0, 0, 0), block(7, 0, 1)}), "block 1: the predictor 7"));
  CHECK(refused(join({block(0, 14, 1)}), "block 0: the scale 14"));
  CHECK(refused(join({block(0, 0, 0), block(0, 0, 3)}), "no block starts its loop"));
}

}  // namespace

int main() {
  decodesTheDifferences();
  predictsFromTheFramesBefore();
  carriesTwoFramesAcrossBlocks();
  readsTheFlags();
  endsAndLoopsASample();
  if (g_failures != 0) std::printf("%d checks failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
