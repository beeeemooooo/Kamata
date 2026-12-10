// The stream player of src/audio (docs/behaviour/audio-mixer.md 9): a stream pulled block by block plays the same as the whole decode, at its pitch, stops, ends and reports it,
// picks its channel pair, and the commands of a bad slot or a missing entry are counted. A made-up stream; no byte of the game is in it.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <span>
#include <vector>

#include "assets/sound/sample_block.h"
#include "assets/sound/sound_stream.h"
#include "audio/command.h"
#include "audio/mixer.h"
#include "audio/output_hash.h"
#include "audio/stream_player.h"
#include "audio/stream_source.h"
#include "check.h"
#include "core/hash.h"
#include "core/status.h"
#include "reverb_fixture.h"

using namespace kamata;
using namespace kamata::audio;

int g_failures = 0;

namespace {

using Bytes = std::vector<std::uint8_t>;

// Rows of `channels` runs of 16 blocks: a predictor of 1 and a scale of 6 on every block (so each block depends on the one before), data bytes from a small generator, the flags
// byte 4 on a channel's second block and the channel's number after.
Bytes makeStream(std::uint32_t channels, std::size_t rows) {
  Bytes bytes(rows * channels * assets::kStreamInterleaveBytes);
  std::uint32_t seed = 12345;
  for (std::size_t row = 0; row < rows; ++row) {
    for (std::uint32_t c = 0; c < channels; ++c) {
      for (std::size_t b = 0; b < assets::kStreamBlocksPerRun; ++b) {
        const std::size_t at = (row * channels + c) * assets::kStreamInterleaveBytes + b * assets::kSampleBlockBytes;
        bytes[at] = 0x16;
        bytes[at + 1] = (row == 0 && b == 1) ? 4 : static_cast<std::uint8_t>(c);
        for (std::size_t i = 2; i < assets::kSampleBlockBytes; ++i) {
          seed = seed * 1664525u + 1013904223u;
          bytes[at + i] = static_cast<std::uint8_t>(seed >> 24);
        }
      }
    }
  }
  return bytes;
}

// A source over made-up streams, by entry; it opens the real decoder over them.
class TestStreams final : public StreamSource {
 public:
  void add(std::uint32_t entry, std::uint32_t channels, std::size_t rows) { streams_[entry] = {channels, makeStream(channels, rows)}; }
  std::unique_ptr<StreamFeed> open(std::uint32_t entry, std::uint32_t channels) const override {
    const auto it = streams_.find(entry);
    if (it == streams_.end()) return nullptr;
    return openDecodedStream(std::make_shared<const Bytes>(it->second.second), channels);
  }
  assets::StreamPcm whole(std::uint32_t entry) const {
    const auto& [channels, bytes] = streams_.at(entry);
    return assets::decodeWholeStream(bytes, channels).value;
  }

 private:
  std::map<std::uint32_t, std::pair<std::uint32_t, Bytes>> streams_;
};

class NoSamples final : public SampleSource {
 public:
  const assets::SoundSample* find(core::SampleRef) const override { return nullptr; }
};

StartStream startStream(std::uint32_t entry, std::uint32_t channels, std::uint16_t pitch = 0x1000) {
  StartStream command;
  command.slot = 0;
  command.entry = entry;
  command.channels = channels;
  command.pitch = PitchRatio{pitch};
  return command;
}

struct Channels {
  std::vector<std::int32_t> left;
  std::vector<std::int32_t> right;
};

// Renders `total` frames in pieces of `piece` (not a multiple of a block), the commands in the first piece.
Channels play(Mixer& mixer, std::vector<Command> commands, std::uint32_t total, std::uint32_t piece) {
  Channels out;
  for (std::uint32_t done = 0; done < total; done += piece) {
    const std::uint32_t frames = std::min(piece, total - done);
    const auto samples = mixer.render(commands, frames);
    commands.clear();
    for (std::size_t i = 0; i < samples.size(); i += 2) {
      out.left.push_back(samples[i]);
      out.right.push_back(samples[i + 1]);
    }
  }
  return out;
}

std::vector<std::int32_t> widen(const std::vector<std::int16_t>& v) { return std::vector<std::int32_t>(v.begin(), v.end()); }

void aStreamPulledAsItPlaysEqualsTheWholeDecode() {
  TestStreams streams;
  streams.add(7, 2, 3);
  const assets::StreamPcm whole = streams.whole(7);
  const std::size_t length = whole.frames[0].size();
  NoSamples samples;
  Mixer mixer(samples, &streams, MixerOutput::Flat);
  // Pieces of 300 frames cut across the blocks (28) and the pulls (448); two pieces past the end.
  const Channels out = play(mixer, {startStream(7, 2)}, static_cast<std::uint32_t>(length) + 600, 300);
  CHECK(out.left.size() == length + 600);
  CHECK((std::vector<std::int32_t>(out.left.begin(), out.left.begin() + static_cast<std::ptrdiff_t>(length)) == widen(whole.frames[0])));
  CHECK((std::vector<std::int32_t>(out.right.begin(), out.right.begin() + static_cast<std::ptrdiff_t>(length)) == widen(whole.frames[1])));
  for (std::size_t f = length; f < out.left.size(); ++f) CHECK(out.left[f] == 0 && out.right[f] == 0);
  const StreamStatus status = mixer.streamStates()[0];
  CHECK(status.state == StreamState::Ended && status.blocks == length / assets::kSampleBlockFrames);
}

void aRenderOfExactlyItsLengthEndsIt() {
  TestStreams streams;
  streams.add(7, 2, 1);
  NoSamples samples;
  Mixer mixer(samples, &streams, MixerOutput::Flat);
  const std::uint32_t length = static_cast<std::uint32_t>(streams.whole(7).frames[0].size());
  play(mixer, {startStream(7, 2)}, length - 1, 100);
  CHECK(mixer.streamStates()[0].state == StreamState::Playing);
  play(mixer, {}, 1, 1);
  CHECK(mixer.streamStates()[0].state == StreamState::Ended);
}

void theStreamPitchConsumesAboutNineTenths() {
  TestStreams streams;
  streams.add(7, 2, 12);
  NoSamples samples;
  Mixer mixer(samples, &streams, MixerOutput::Flat);
  play(mixer, {startStream(7, 2, kStreamPitch)}, 4000, 800);
  // 4,000 frames at 0xEB3 / 0x1000 are 3,674.8 frames of the stream: 131 whole blocks of 28, the marks of block 131 are the channel's own number (0).
  const StreamStatus status = mixer.streamStates()[0];
  CHECK(status.state == StreamState::Playing && status.blocks == 131);
  CHECK(status.marks == 0);
  // The block the first piece of the game's marks sits in: block 1 has the 4.
  Mixer early(samples, &streams, MixerOutput::Flat);
  play(early, {startStream(7, 2)}, 28 + 5, 33);
  CHECK(early.streamStates()[0].blocks == 1 && early.streamStates()[0].marks == 4);
}

void aStopSilencesTheSlot() {
  TestStreams streams;
  streams.add(7, 2, 3);
  NoSamples samples;
  Mixer mixer(samples, &streams, MixerOutput::Flat);
  play(mixer, {startStream(7, 2)}, 1000, 500);
  CHECK(mixer.streamStates()[0].state == StreamState::Playing);
  const Channels after = play(mixer, {StopStream{0}}, 100, 100);
  CHECK(mixer.streamStates()[0] == StreamStatus{});
  for (const std::int32_t value : after.left) CHECK(value == 0);
}

void theLevelsAndThePairsAndAClip() {
  TestStreams streams;
  streams.add(2, 4, 2);
  streams.add(9, 1, 2);
  const assets::StreamPcm four = streams.whole(2);
  const assets::StreamPcm clip = streams.whole(9);
  NoSamples samples;

  Mixer second(samples, &streams, MixerOutput::Flat);
  StartStream pair1 = startStream(2, 4);
  pair1.pair = 1;
  const Channels pairOut = play(second, {pair1}, 700, 700);
  CHECK((std::vector<std::int32_t>(pairOut.left.begin(), pairOut.left.begin() + 700) == widen(std::vector<std::int16_t>(four.frames[2].begin(), four.frames[2].begin() + 700))));
  CHECK((std::vector<std::int32_t>(pairOut.right.begin(), pairOut.right.begin() + 700) == widen(std::vector<std::int16_t>(four.frames[3].begin(), four.frames[3].begin() + 700))));

  Mixer mono(samples, &streams, MixerOutput::Flat);
  StartStream clipStart = startStream(9, 1);
  clipStart.left = kFullLevel;
  clipStart.right = kFullLevel / 2;
  const Channels clipOut = play(mono, {clipStart}, 200, 200);
  bool halved = true;
  for (std::size_t f = 0; f < 200; ++f) {
    halved = halved && clipOut.left[f] == clip.frames[0][f] && clipOut.right[f] == clip.frames[0][f] * (kFullLevel / 2) / kFullLevel;
  }
  CHECK(halved);

  // A level set while it plays changes the next frames; a negative one inverts.
  Mixer louder(samples, &streams, MixerOutput::Flat);
  play(louder, {startStream(9, 1)}, 100, 100);
  const Channels inverted = play(louder, {SetStreamLevel{0, -kFullLevel, 0}}, 100, 100);
  bool same = true;
  for (std::size_t f = 0; f < 100; ++f) same = same && inverted.left[f] == -clip.frames[0][100 + f] && inverted.right[f] == 0;
  CHECK(same);
}

// Kamata#23: a playing four-channel stream switched to its second pair (the status report's car loop to its engine loop). What the slot had already pulled plays out on the first pair; the runs pulled after
// the switch are the second pair's, at the same place in the stream (the music goes on, it does not restart). A pair the stream has not, on a playing slot, is counted; an idle slot ignores it.
void aPlayingStreamSwitchesItsPair() {
  TestStreams streams;
  streams.add(2, 4, 3);
  streams.add(7, 2, 1);
  const assets::StreamPcm four = streams.whole(2);
  NoSamples samples;
  Mixer mixer(samples, &streams, MixerOutput::Flat);
  constexpr std::uint32_t kRun = assets::kStreamBlocksPerRun * assets::kSampleBlockFrames;   // 448 frames: one pull
  const Channels before = play(mixer, {startStream(2, 4)}, 100, 100);
  const Channels after = play(mixer, {SetStreamPair{0, 1}}, 3 * kRun - 100, 50);
  CHECK(mixer.ignored().badStream == 0);
  bool firstPair = true, secondPair = true;
  for (std::uint32_t f = 0; f < 100; ++f) firstPair = firstPair && before.left[f] == four.frames[0][f] && before.right[f] == four.frames[1][f];
  for (std::uint32_t f = 100; f < kRun; ++f) firstPair = firstPair && after.left[f - 100] == four.frames[0][f] && after.right[f - 100] == four.frames[1][f];   // pulled before the switch
  for (std::uint32_t f = 2 * kRun; f < 3 * kRun; ++f) secondPair = secondPair && after.left[f - 100] == four.frames[2][f] && after.right[f - 100] == four.frames[3][f];   // pulled after it
  CHECK(firstPair);
  CHECK(secondPair);
  Mixer two(samples, &streams, MixerOutput::Flat);
  play(two, {startStream(7, 2), SetStreamPair{0, 1}, SetStreamPair{1, 1}}, 10, 10);   // a two-channel stream has no second pair; slot 1 plays nothing
  CHECK(two.ignored().badStream == 1);
}

void badCommandsAreCounted() {
  TestStreams streams;
  streams.add(7, 2, 1);
  NoSamples samples;
  Mixer mixer(samples, &streams, MixerOutput::Flat);
  StartStream badSlot = startStream(7, 2);
  badSlot.slot = kStreamSlotCount;
  StartStream badPair = startStream(7, 2);
  badPair.pair = 1;  // two channels have no second pair
  StartStream badClipPair = startStream(7, 1);
  badClipPair.pair = 1;
  mixer.render(std::vector<Command>{badSlot, badPair, badClipPair, startStream(8, 2), StopStream{9}, SetStreamLevel{9, 0, 0}}, 1);
  CHECK(mixer.ignored().badStream == 5 && mixer.ignored().missingStream == 1);
  // The wrong channel count for an entry is a stream that cannot be opened.
  Mixer wrong(samples, &streams, MixerOutput::Flat);
  wrong.render(std::vector<Command>{startStream(7, 4)}, 1);
  CHECK(wrong.ignored().missingStream == 1 && wrong.streamStates()[0].state == StreamState::Idle);
  // Without a source every start is a missing stream.
  Mixer none(samples, nullptr, MixerOutput::Flat);
  none.render(std::vector<Command>{startStream(7, 2)}, 1);
  CHECK(none.ignored().missingStream == 1);
}

void aStartReplacesAndAReverbSendIsHeard() {
  TestStreams streams;
  streams.add(7, 2, 2);
  NoSamples samples;
  Mixer mixer(samples, &streams, MixerOutput::Flat);
  play(mixer, {startStream(7, 2)}, 500, 500);
  play(mixer, {startStream(7, 2)}, 10, 10);
  CHECK(mixer.streamStates()[0].blocks == 0);  // it began again

  // A stream's send goes to the second half's reverb; after the stream ends the tail goes on.
  const assets::ReverbModes modes = test::echoModes();   // the second half's echo (mode 3) is 1,000 frames and a little more
  Mixer wet(samples, &streams, MixerOutput::Flat, &modes);
  StartStream sending = startStream(7, 2);
  sending.reverbSend = true;
  const std::uint32_t length = static_cast<std::uint32_t>(streams.whole(7).frames[0].size());
  const Channels out = play(wet, {sending, SetReverb{3, 0x7FFF, 0x7FFF, 1}}, length + 3000, 800);
  bool tail = false;
  for (std::size_t f = length + 100; f < out.left.size(); ++f) tail = tail || out.left[f] != 0;
  CHECK(tail);
}

// A feed over made-up frames that refuses the `failAt`th pull (counting from 1): what a decoder that meets a bad block does.
class FailingFeed final : public StreamFeed {
 public:
  explicit FailingFeed(std::size_t failAt) : failAt_(failAt) {}
  std::uint32_t channels() const override { return 2; }
  core::Outcome<assets::StreamPcm> next(std::size_t blocks) override {
    if (++pulls_ == failAt_) return core::Outcome<assets::StreamPcm>::failure("a block the decoder refuses");
    assets::StreamPcm pcm;
    pcm.frames.assign(2, std::vector<std::int16_t>(blocks * assets::kSampleBlockFrames, 1000));
    pcm.flags.assign(2, std::vector<std::uint8_t>(blocks, 0));
    return core::Outcome<assets::StreamPcm>::success(std::move(pcm));
  }

 private:
  std::size_t failAt_;
  std::size_t pulls_ = 0;
};

class FailingStreams final : public StreamSource {
 public:
  std::unique_ptr<StreamFeed> open(std::uint32_t, std::uint32_t) const override { return std::make_unique<FailingFeed>(3); }
};

void aFeedThatFailsEndsItsSlotAndIsCounted() {
  FailingStreams streams;
  NoSamples samples;
  Mixer mixer(samples, &streams, MixerOutput::Flat);
  // Two pulls of 448 frames play at unit pitch; the third fails: the slot plays 896 frames of 1000 and then ends.
  const Channels out = play(mixer, {startStream(0, 2)}, 1200, 400);
  CHECK(mixer.ignored().streamFailed == 1);
  CHECK(mixer.streamStates()[0].state == StreamState::Ended);
  CHECK(out.left[0] == 1000 && out.left[895] == 1000 && out.left[896] == 0 && out.left[1199] == 0);
}

void badBytesAndANullSourceAreRefused() {
  const auto held = [](Bytes bytes) { return std::make_shared<const Bytes>(std::move(bytes)); };
  CHECK(openDecodedStream(held({}), 2) == nullptr);
  CHECK(openDecodedStream(held(makeStream(2, 1)), 4) == nullptr);  // two channels' row read as four: not whole rows
  CHECK(openDecodedStream(held(makeStream(2, 1)), 0) == nullptr);
  CHECK(openDecodedStream(held(makeStream(2, 1)), 2) != nullptr);
  StreamPlayer player(nullptr);
  CHECK(player.start(startStream(7, 2)) == StreamPlayer::StartResult::Missing);
  CHECK(player.status()[0].state == StreamState::Idle);
}

// A reader over made-up bytes that counts its reads and can be made to fail from the n-th.
class CountingReader final : public StreamEntryReader {
 public:
  explicit CountingReader(Bytes bytes) : bytes_(std::move(bytes)) {}
  core::Outcome<std::uint64_t> size(std::uint32_t entry) override {
    return entry == 1 ? core::Outcome<std::uint64_t>::success(bytes_.size()) : core::Outcome<std::uint64_t>::failure("no such entry");
  }
  core::Status read(std::uint32_t, std::uint64_t offset, std::span<std::uint8_t> out) override {
    ++reads;
    bytesRead += out.size();
    if (failFrom != 0 && reads >= failFrom) return core::failed("read refused");
    if (offset + out.size() > bytes_.size()) return core::failed("past the end");
    std::copy_n(bytes_.begin() + static_cast<std::ptrdiff_t>(offset), out.size(), out.begin());
    return core::done();
  }
  std::size_t reads = 0, bytesRead = 0, failFrom = 0;

 private:
  Bytes bytes_;
};

// The streamed feed gives the very blocks the whole decode gives, reads the entry in pieces of the read-ahead (not all at once, never past the end) and ends where the entry does.
void streamedFeedMatchesWhole(std::uint32_t channels, std::size_t rows, std::size_t readAheadBytes, std::size_t expectedReads) {
  const Bytes bytes = makeStream(channels, rows);
  const assets::StreamPcm whole = assets::decodeWholeStream(bytes, channels).value;
  auto reader = std::make_shared<CountingReader>(bytes);
  auto feed = openStreamedEntry(reader, 1, channels, readAheadBytes);
  CHECK(feed != nullptr && openStreamedEntry(reader, 2, channels, readAheadBytes) == nullptr);
  if (!feed) return;
  CHECK(reader->reads == 0);   // opening reads nothing
  assets::StreamPcm got;
  got.frames.resize(channels);
  got.flags.resize(channels);
  for (;;) {
    const auto pulled = feed->next(assets::kStreamBlocksPerRun);   // one run per channel per pull, as the player does (its kPullBlocks)
    CHECK(pulled.ok());
    if (!pulled.ok() || pulled.value.frames.empty() || pulled.value.frames[0].empty()) break;
    for (std::uint32_t c = 0; c < channels; ++c) {
      got.frames[c].insert(got.frames[c].end(), pulled.value.frames[c].begin(), pulled.value.frames[c].end());
      got.flags[c].insert(got.flags[c].end(), pulled.value.flags[c].begin(), pulled.value.flags[c].end());
    }
  }
  CHECK(got.frames == whole.frames && got.flags == whole.flags && !whole.frames.empty());   // every channel's samples and flags are the whole decode's
  CHECK(reader->reads == expectedReads && reader->bytesRead == bytes.size());                // each byte read once, in the pieces the read-ahead makes, the last one short
}

// The streamed feed gives the very blocks the whole decode gives, reads the entry in pieces of the read-ahead (not all at once, never past the end) and ends where the entry does.
void aStreamedFeedDecodesTheSameInPieces() {
  streamedFeedMatchesWhole(2, 40, 0x1000, 5);           // 40 rows of 0x200 bytes in pieces of 8 rows
  streamedFeedMatchesWhole(2, 43, 0x1000, 6);           // the last piece is 3 rows
  streamedFeedMatchesWhole(1, 25, 0x400, 7);            // mono: rows of 0x100 bytes, pieces of 4 rows, the last one row
  streamedFeedMatchesWhole(4, 10, 0x1000 + 0x123, 3);   // four channels (rows of 0x400): a read-ahead that is not whole rows is rounded down to 4 rows: 4, 4, 2
  streamedFeedMatchesWhole(2, 3, 0x10, 3);              // a read-ahead smaller than a row still reads one row at a time
}

// A range of an entry (the music player's DJ clips inside their package): the blocks are the whole decode of those bytes alone, the reads stay inside the range, and a range past the entry's end is cut there.
void aStreamedRangeDecodesItsBytesAlone() {
  const Bytes entry = makeStream(1, 30);
  const Bytes part(entry.begin() + 5 * 0x100, entry.begin() + 17 * 0x100);
  const assets::StreamPcm whole = assets::decodeWholeStream(part, 1).value;
  auto reader = std::make_shared<CountingReader>(entry);
  auto feed = openStreamedRange(reader, 1, 5 * 0x100, 12 * 0x100, 1, 0x400);
  CHECK(feed != nullptr && openStreamedRange(reader, 1, 30 * 0x100, 0x100, 1) == nullptr && openStreamedRange(reader, 2, 0, 0x100, 1) == nullptr);
  if (!feed) return;
  std::vector<std::int16_t> got;
  for (;;) {
    const auto pulled = feed->next(assets::kStreamBlocksPerRun);
    CHECK(pulled.ok());
    if (!pulled.ok() || pulled.value.frames.empty() || pulled.value.frames[0].empty()) break;
    got.insert(got.end(), pulled.value.frames[0].begin(), pulled.value.frames[0].end());
  }
  CHECK(got == whole.frames[0] && reader->bytesRead == part.size());
  auto cut = openStreamedRange(reader, 1, 25 * 0x100, 20 * 0x100, 1);   // 5 rows are left in the entry
  std::size_t frames = 0;
  for (; cut;) {
    const auto pulled = cut->next(assets::kStreamBlocksPerRun);
    if (!pulled.ok() || pulled.value.frames.empty() || pulled.value.frames[0].empty()) break;
    frames += pulled.value.frames[0].size();
  }
  CHECK(cut != nullptr && frames == 5 * assets::kStreamBlocksPerRun * assets::kSampleBlockFrames);
}

void aStreamedFeedWhoseReadFailsReportsIt() {
  auto reader = std::make_shared<CountingReader>(makeStream(2, 40));
  reader->failFrom = 2;
  auto feed = openStreamedEntry(reader, 1, 2, 0x1000);
  CHECK(feed != nullptr);
  if (!feed) return;
  bool failed = false;
  for (int pulls = 0; pulls < 200 && !failed; ++pulls) {
    const auto got = feed->next(assets::kStreamBlocksPerRun);
    failed = !got.ok();
    if (got.ok() && (got.value.frames.empty() || got.value.frames[0].empty())) break;
  }
  CHECK(failed);
}

void aFailedStartDoesNotMarkTheReverbUsed() {
  // A start whose entry is missing, with its send on, only counts as missing and plays nothing (that the reverb stays unused is not observable but in its cost).
  TestStreams streams;
  NoSamples samples;
  Mixer mixer(samples, &streams, MixerOutput::Flat);
  StartStream missing = startStream(8, 2);
  missing.reverbSend = true;
  const Channels out = play(mixer, {missing, SetReverb{std::nullopt, 0, 0, 1}}, 800, 800);
  for (const std::int32_t v : out.left) CHECK(v == 0);
  CHECK(mixer.ignored().missingStream == 1);
}

void theMixedStreamHashIsStable() {
  TestStreams streams;
  streams.add(7, 2, 2);
  streams.add(2, 4, 1);
  NoSamples samples;
  const auto run = [&] {
    Mixer mixer(samples, &streams, MixerOutput::Flat);
    std::uint64_t hash = core::kFnvOffset;
    for (int tick = 0; tick < 12; ++tick) {
      std::vector<Command> commands;
      if (tick == 0) commands = {startStream(7, 2, kStreamPitch)};
      if (tick == 2) {
        StartStream second = startStream(2, 4, 0x1400);
        second.slot = 1;
        second.pair = 1;
        commands = {second};
      }
      if (tick == 5) commands = {SetStreamLevel{0, 0x1000, 0x3000}};
      if (tick == 8) commands = {StopStream{1}};
      hash = hashOutput(mixer.render(commands, 800), hash);
    }
    return hash;
  };
  const std::uint64_t first = run();
  CHECK(first == run());
  // A literal, so every compiler and the sanitiser check the same number (this made-up script of commands has no other reference): FNV-1a 64 of the mixed samples.
  CHECK(first == 0x2FC2DA58CB0DF623ull);
  CHECK(first != core::kFnvOffset);
}

}  // namespace

int main() {
  aStreamPulledAsItPlaysEqualsTheWholeDecode();
  aRenderOfExactlyItsLengthEndsIt();
  theStreamPitchConsumesAboutNineTenths();
  aStopSilencesTheSlot();
  theLevelsAndThePairsAndAClip();
  aPlayingStreamSwitchesItsPair();
  badCommandsAreCounted();
  aStartReplacesAndAReverbSendIsHeard();
  aFeedThatFailsEndsItsSlotAndIsCounted();
  badBytesAndANullSourceAreRefused();
  aStreamedFeedDecodesTheSameInPieces();
  aStreamedRangeDecodesItsBytesAlone();
  aStreamedFeedWhoseReadFailsReportsIt();
  aFailedStartDoesNotMarkTheReverbUsed();
  theMixedStreamHashIsStable();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("audio stream: all checks passed\n");
  return 0;
}
