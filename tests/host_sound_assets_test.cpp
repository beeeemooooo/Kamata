// What the mixer plays from (src/host/sound_assets.*, docs/behaviour/audio-host.md 3): a stream the cache does not hold is not there, and, over the user's disc (the folder in
// KAMATA_DISC_FOLDER; the disc part is skipped with code 77 when it is not set), a bank is decoded, an entry with no samples and an entry that does not exist are refused naming
// the entry.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "audio/stream_source.h"
#include "core/outcome.h"
#include "core/status.h"

#include "core/race_mode.h"
#include "assets/game_files.h"
#include "check.h"
#include "host/archive_stream_reader.h"
#include "host/sound_assets.h"
#include "host/sound_wants.h"
#include "sim/intro_stage.h"
#include "sim/race.h"
#include "sim/race_config.h"
#include "sim/sim_data.h"

using namespace kamata;
using namespace kamata::host;

int g_failures = 0;

namespace {

void aStreamThatWasNotCachedIsNotThere() {
  MixerStreams streams;
  CHECK(streams.open(5, 2) == nullptr);
  streams.add(6, {1, 2, 3});   // held, but not a stream of two channels: the decoder refuses it
  CHECK(streams.open(6, 2) == nullptr);
  CHECK(streams.open(5, 2) == nullptr);
}

// The cache keeps one copy of an entry, however often it is played: the feeds it opens share the bytes, and a clip and a stream have keys that never meet.
void feedsShareTheBytesAndKeysNeverMeet() {
  MixerStreams streams;
  std::vector<std::uint8_t> row(0x200, 0);   // two channels of one run of 0x100 bytes: all-zero blocks
  streams.add(streamKeyOfEntry(9), row);
  streams.add(streamKeyOfClip(0), std::vector<std::uint8_t>(0x100, 0));
  const auto first = streams.open(streamKeyOfEntry(9), 2);
  const auto second = streams.open(streamKeyOfEntry(9), 2);
  CHECK(first != nullptr && second != nullptr && first.get() != second.get());
  CHECK(streams.open(streamKeyOfClip(0), 1) != nullptr);
  CHECK(streams.open(streamKeyOfClip(9), 1) == nullptr && streams.open(streamKeyOfEntry(0), 1) == nullptr);   // clip 9 is not entry 9, and clip 0 is not entry 0
  CHECK(streamKeyOfClip(0) != streamKeyOfEntry(0) && streamKeyOfClip(1000) != streamKeyOfEntry(1000));
}

// What a race's tables name, from a table made by hand: each bank of a group once and in order (the unused records and the archive's first entry are none), the flyover's cue when the
// table of streams reaches it, every clip in its order, and nothing for a run with no sound.
void theWantsAreWhatTheTablesName() {
  sim::SoundData data;
  CHECK(soundWantsOf(data).banks.empty());   // not enabled: nothing
  data.enabled = true;
  data.groups.resize(5);
  data.groups[0].sample = {0, 0};
  data.groups[1].sample = {909, 3};
  data.groups[2].sample = {12, 0};
  data.groups[3].sample = {909, 4};   // the same bank again
  data.groups[4].sample = {0, 7};
  data.clips = {{31, sim::kWholeEntry}, {40, 2}, {40, 5}};
  const SoundWants wants = soundWantsOf(data);
  CHECK((wants.banks == std::vector<std::uint32_t>{909, 12}));
  CHECK(wants.clips.size() == 3 && wants.clips[0].entry == 31 && wants.clips[0].section == kWholeClipEntry && wants.clips[1].entry == 40 && wants.clips[1].section == 2 && wants.clips[2].section == 5);
}

// The music is not in memory: a source given a reader streams any archive entry's key from it (no entry is preloaded, so any stream can start at any time), holds no bytes for it, and a clip's key is held or not there.
void aStreamKeyStreamsFromTheReaderAndHoldsNothing() {
  struct Reader final : audio::StreamEntryReader {
    core::Outcome<std::uint64_t> size(std::uint32_t entry) override { return entry == 7 ? core::Outcome<std::uint64_t>::success(0x400) : core::Outcome<std::uint64_t>::failure("no such entry"); }
    core::Status read(std::uint32_t, std::uint64_t, std::span<std::uint8_t> out) override {
      std::fill(out.begin(), out.end(), std::uint8_t{0});
      return core::done();
    }
  };
  MixerStreams streams;
  CHECK(streams.open(streamKeyOfEntry(7), 2) == nullptr);   // no reader: not there
  streams.streamFrom(std::make_shared<Reader>());
  CHECK(streams.open(streamKeyOfEntry(7), 2) != nullptr);
  CHECK(streams.open(streamKeyOfEntry(8), 2) == nullptr);   // the reader has no such entry
  CHECK(streams.open(streamKeyOfClip(0), 1) == nullptr);    // a clip is held or it is not there
  CHECK(streams.heldBytes() == 0);                          // nothing of the music is in memory
}

// A reader over a disc that does not open: the failure is said once (when it is prepared), cached (the disc is not tried again) and every call fails.
void aReaderOverNoDiscSaysOnceAndKeepsFailing() {
  ArchiveStreamReader reader(assets::GameSource{std::filesystem::path("no-such-disc-folder-for-the-test"), {}});
  CHECK(!reader.hasSaid());
  reader.prepare();
  CHECK(reader.hasSaid());
  CHECK(!reader.size(7).ok());
  std::uint8_t byte = 0;
  CHECK(!reader.read(7, 0, std::span<std::uint8_t>(&byte, 1)).ok());
  CHECK(!reader.size(7).ok());
}

// Over the disc: an entry outside the table and a compressed entry are refused without a word (and a later real failure would still be said); a plain entry's size and a range of it read.
void aReaderOverTheDiscRefusesWithoutSayingAndReads(assets::GameFiles& game) {
  if (!game.source()) return;
  ArchiveStreamReader reader(*game.source());
  reader.prepare();
  CHECK(!reader.hasSaid());
  CHECK(!reader.size(99999999).ok() && !reader.hasSaid());
  std::size_t compressedEntry = 0, plainEntry = 0;
  bool haveCompressed = false, havePlain = false;
  for (std::size_t i = 0; i < 4096 && (!haveCompressed || !havePlain); ++i) {
    const auto entry = game.archive().entry(i);
    if (!entry.ok()) break;
    if (entry.value.compressed() && !haveCompressed) compressedEntry = i, haveCompressed = true;
    if (!entry.value.compressed() && entry.value.storedBytes >= 64 && !havePlain) plainEntry = i, havePlain = true;
  }
  CHECK(haveCompressed && havePlain);
  if (haveCompressed) CHECK(!reader.size(static_cast<std::uint32_t>(compressedEntry)).ok() && !reader.hasSaid());
  if (havePlain) {
    const auto size = reader.size(static_cast<std::uint32_t>(plainEntry));
    CHECK(size.ok() && size.value >= 64);
    std::vector<std::uint8_t> head(64);
    CHECK(reader.read(static_cast<std::uint32_t>(plainEntry), 0, head).ok());
    const auto whole = game.archive().readUnpacked(plainEntry);
    CHECK(whole.ok() && whole.value.size() >= 64);
    if (whole.ok() && whole.value.size() >= 64) CHECK(std::equal(head.begin(), head.end(), whole.value.begin()));
    CHECK(!reader.hasSaid());
  }
  std::uint8_t byte = 0;
  CHECK(!reader.read(99999999, 0, std::span<std::uint8_t>(&byte, 1)).ok() && reader.hasSaid());   // a real read failure is said
}

bool overTheDisc() {
  const char* folder = std::getenv("KAMATA_DISC_FOLDER");
  if (folder == nullptr || *folder == 0) return false;
  auto game = assets::GameFiles::open(folder);
  CHECK(game.ok());
  if (!game.ok()) return true;
  aReaderOverTheDiscRefusesWithoutSayingAndReads(*game.value);

  const auto good = loadSoundAssets(*game.value, SoundWants{{909}, {}});
  CHECK(good.ok());
  if (good.ok()) CHECK(good.value.banks.find({909, 0}) != nullptr);

  const auto missing = loadSoundAssets(*game.value, SoundWants{{909, 99999}, {}});
  CHECK(!missing.ok() && missing.error.find("99999") != std::string::npos);

  const auto noSamples = loadSoundAssets(*game.value, SoundWants{{910}, {}});   // a table of sounds: the header again and words
  CHECK(!noSamples.ok() && noSamples.error.find("910") != std::string::npos && noSamples.error.find("no samples") != std::string::npos);

  // The announcer's clips as the loader names them (sound_clips_load.cpp): a section of the pack 0x448, and a whole entry from 0x449. The music is not loaded: its entry opens from the disc.
  const auto clips = loadSoundAssets(*game.value, SoundWants{{}, {{0x448, 0}, {0x449, kWholeClipEntry}}});
  CHECK(clips.ok());
  if (clips.ok()) {
    CHECK(clips.value.streams.open(streamKeyOfClip(0), 1) != nullptr && clips.value.streams.open(streamKeyOfClip(1), 1) != nullptr);
    CHECK(clips.value.streams.open(streamKeyOfEntry(37), 2) != nullptr && clips.value.streams.open(streamKeyOfClip(2), 1) == nullptr);
    CHECK(clips.value.streams.heldBytes() < 4 * 1024 * 1024);   // clips only: no music entry (12 to 16 MB each) is held
  }
  const auto noSection = loadSoundAssets(*game.value, SoundWants{{}, {{0x448, 9999}}});
  CHECK(!noSection.ok() && noSection.error.find("sound clip 0") != std::string::npos && noSection.error.find("9999") != std::string::npos);
  return true;
}

}  // namespace

int main() {
  aStreamThatWasNotCachedIsNotThere();
  feedsShareTheBytesAndKeysNeverMeet();
  theWantsAreWhatTheTablesName();
  aStreamKeyStreamsFromTheReaderAndHoldsNothing();
  aReaderOverNoDiscSaysOnceAndKeepsFailing();
  const bool disc = overTheDisc();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("host_sound_assets: all checks passed%s\n", disc ? "" : " (the disc part was skipped)");
  return disc ? 0 : 77;
}
